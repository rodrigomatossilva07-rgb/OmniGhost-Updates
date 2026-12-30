# OmniGhost V2 — Account & Service Infrastructure Architecture

## Visão Geral

Reestruturação completa da infraestrutura de contas e serviços do OmniGhost V1,
utilizando o **Supabase** como plataforma central de autenticação e armazenamento
de dados. Integra Site OmniGhost, Supabase, Stripe, Bot do Discord, Cloudflared,
aplicação Windows e Painel de Administração.

**Não foram alteradas funcionalidades relacionadas com os jogos.**

---

## 1. Arquitetura de Componentes

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         CLIENTES / UTILIZADORES                          │
├─────────────────┬─────────────────┬─────────────────┬───────────────────┤
│  Site Web       │  App Windows    │  Bot Discord    │  Painel Admin     │
│  (React/Vite)   │  (C++20)        │  (Node.js)      │  (C++ ImGui +     │
│  Cloudflare     │  Win32 + ImGui  │  discord.js     │   Web API)        │
│  Workers/Pages  │  DMA Overlay    │  Render.com     │                   │
└────────┬────────┴────────┬────────┴────────┬────────┴────────┬──────────┘
         │                 │                 │                 │
         └─────────────────┴─────────────────┴─────────────────┘
                           │
                    ┌──────▼──────┐
                    │   Supabase  │
                    │  (Postgres  │
                    │   + Auth)   │
                    └──────┬──────┘
                           │
             ┌─────────────┼─────────────┐
             │             │             │
      ┌──────▼──────┐ ┌────▼────┐ ┌──────▼──────┐
      │   Stripe    │ │ Discord │ │  Cloudflared│
      │  Pagamentos │ │  OAuth2 │ │  Túnel VPN  │
      └─────────────┘ └─────────┘ └─────────────┘
```

### Responsabilidades

| Componente | Responsabilidade |
|------------|-----------------|
| **Supabase Auth** | Registo, login, recuperação de palavra-passe, alteração de email/nome, sessões JWT |
| **Site OmniGhost** | Interface web, checkout Stripe, gestão de conta, painel admin web |
| **App Windows** | Overlay DMA, autenticação via Supabase, sessões no Credential Manager |
| **Bot Discord** | Associação de contas, notificações DM, recuperação via bot, alertas admin |
| **Stripe** | Pagamentos, faturas, webhooks, renovações manuais |
| **Cloudflared** | Túnel seguro para acesso remoto ao painel/admin |

---

## 2. Base de Dados (Supabase)

### Novas Tabelas (migração 003)

| Tabela | Descrição |
|--------|-----------|
| `user_sessions` | Sessões de launcher e web, com token hash, expiração, revogação |
| `account_deletion_requests` | Pedidos de eliminação com período de graça de 7 dias |
| `audit_logs` | Log de ações administrativas, alterações de conta, eventos de segurança |
| `payment_webhooks` | Webhooks Stripe/crypto com idempotência (prevenção de duplicados) |
| `subscription_notifications` | Notificações de expiração (7/3/1 dias) |
| `maintenance_mode` | Modo de manutenção configurável via painel admin |
| `service_status` | Estado dos serviços (operational/degraded/partial_outage/major_outage/maintenance) |
| `email_delivery_log` | Registo de entrega de emails |
| `discord_notification_log` | Registo de notificações Discord |
| `backup_jobs` | Registo de backups automáticos |
| `password_reset_requests` | Pedidos de recuperação de palavra-passe (rate-limited) |

### Tabelas Existentes Reutilizadas

| Tabela | Uso |
|--------|-----|
| `auth.users` (Supabase Auth) | Contas centrais |
| `licenses` | Licenças de produtos (jogos) |
| `subscriptions` | Subscrições recorrentes |
| `stripe_purchases` / `crypto_orders` | Compras registadas |
| `admin_users` | Perfis de staff/admin |
| `admin_audit_log` | Log de ações administrativas |
| `admin_refund_requests` | Pedidos de reembolso |
| `webhook_events` | Eventos de webhook |

### Políticas RLS (migração 004)

Todas as novas tabelas têm Row Level Security ativada:
- Utilizadores vêem apenas os seus próprios dados (`user_sessions`, `account_deletion_requests`, `subscription_notifications`)
- Apenas `service_role` pode gerir tabelas sensíveis (`audit_logs`, `payment_webhooks`, `maintenance_mode`, `service_status`, logs de email/Discord/backup)
- Público pode ler `maintenance_mode` e `service_status` (página de estado)

---

## 3. Autenticação (Supabase Auth)

### Fluxos Implementados

```
Registo:         Email + password → Supabase Auth → Email de confirmação opcional → Login automático
Login:           Email + password → Supabase Auth → JWT armazenado no Credential Manager
Recuperação:     Email → Supabase resetPasswordForEmail → Link seguro → Nova password
Alteração email: Password atual + novo email → Supabase updateUser → Verificação
Alteração nome:  Supabase updateUser metadata display_name
Associação Discord: OAuth2 oficial → Supabase user_metadata discord_id/username
```

### Sessões (Windows Credential Manager)

A aplicação Windows armazena tokens de sessão no **Windows Credential Manager** via `CredWriteW`/`CredReadW`/`CredDeleteW` (`target: OmniGhost/LauncherSession/v1`). Nunca são armazenadas passwords em texto simples.

### Estados de Sessão Distinguidos

| Estado | Código | Ação do Utilizador |
|--------|--------|-------------------|
| Expirada | `supabase.session_unauthorized` | Fazer login novamente |
| Revogada | `supabase.session_forbidden` | Fazer login novamente |
| Falha de ligação | `supabase.connection_failed` | Tentar novamente (não elimina conta) |
| Servidor indisponível | `supabase.unavailable` | Tentar novamente mais tarde |
| Credenciais inválidas | `supabase.invalid_input` | Corrigir email/password |

### Rate Limiting (Login)

- Máximo 5 tentativas de login por email em 15 minutos
- Após 5 falhas, bloqueio de 5 minutos
- Implementado via Supabase RPC `consume_rate_limit`

---

## 4. Integração C++ — SupabaseAuthProvider

### Ficheiros Criados/Modificados

| Ficheiro | Descrição |
|----------|-----------|
| `src/auth/core/supabase_auth_provider.h` | Interface do provider Supabase |
| `src/auth/core/supabase_auth_provider.cpp` | Implementação REST contra Supabase Auth |
| `src/auth/licensing/license_service.cpp` | Altered: SupabaseAuthProvider como provider primário (fallback: Falso → Falso) |

### Operações Suportadas

- `Login(email, password)` — Autenticação via `/auth/v1/token?grant_type=password`
- `Register(email, password, licenseKey)` — Registo via `/auth/v1/signup`
- `Activate(licenseKey)` — Ativação de licença via RPC `activate_license`
- `Upgrade(username, licenseKey)` — Upgrade via RPC `upgrade_license`
- `ResetPassword(email)` — Recuperação via `/auth/v1/recover`
- `UpdatePassword(newPassword)` — Alteração de password (sessão ativa)
- `UpdateEmail(newEmail)` — Alteração de email (sessão ativa)
- `UpdateUsername(newUsername)` — Alteração de nome (sessão ativa)
- `LinkDiscord(discordId, discordUsername)` — Associar Discord
- `UnlinkDiscord()` — Desassociar Discord
- `CheckSession()` — Validar sessão via `/auth/v1/user`

### Integração com LicenseGateway

O `LicenseGateway` agora usa `SupabaseAuthProvider` como provider primário. Se falhar, faz fallback para `FakeProviderForFallback` (compatibilidade com licenças existentes).

### Segurança no C++

- Tokens são limpos da memória com `SecureZeroMemory` após uso
- Corpo de pedidos HTTP é limpo após envio
- Nunca são logadas passwords ou tokens
- Validação de entrada (tamanhos máximos, caracteres inválidos)
- Timeouts de 45s em pedidos HTTP

---

## 5. Integração com Stripe

### Mantido

- Histórico de compras (tabela `licenses` com `stripe_checkout_session_id`)
- Confirmação de pagamentos (webhooks Stripe)
- Emissão de faturas (via Stripe)
- Envio de faturas por email (Resend)
- Notificações de confirmação de compra
- Sincronização de reembolsos (`admin_refund_requests`)
- Validação de webhooks (assinatura Stripe)
- Prevenção de duplicados (tabela `payment_webhooks` com `event_id` único)
- Registo de erros de pagamento
- Reconciliação financeira

### Webhooks (Idempotência)

Cada evento Stripe é armazenado em `payment_webhooks` com `provider + event_id` como chave única. Eventos já processados são ignorados.

### Renovações

Apenas renovações manuais. Não há cobranças automáticas recorrentes implementadas nesta fase.

---

## 6. Integração com Discord

### Bot Existente (Reutilizado)

Não foi criado um novo bot. O bot existente em `Discord Bot/` foi estendido com:

| Funcionalidade | Descrição |
|---------------|-----------|
| `/recover-password` | Inicia recuperação de password via email |
| Notificações de compra | DM privado ao comprador + DM privado ao proprietário |
| Alertas de segurança | Login suspeito, alteração de password/email, associação Discord |
| Sincronização de cargos | Cargos Discord baseados em licenças |

### Notificações Administrativas

Enviadas por DM ao proprietário (`OMNIGHOST_OWNER_DISCORD_ID`) apenas para:
- Novas compras ✅

NÃO enviadas para:
- Novos registos ❌
- Reembolsos ❌
- Resumos diários de vendas ❌

### Falha de DM

Se uma mensagem privada não puder ser entregue, a falha é registada em `discord_notification_log` sem interromper a operação principal.

---

## 7. Eliminação de Conta

### Fluxo

1. Utilizador pede eliminação na secção Definições da conta
2. É apresentado aviso claro sobre consequências
3. Pedido é registado em `account_deletion_requests` com `scheduled_deletion_at` = agora + 7 dias
4. Email de confirmação enviado com:
   - Data do pedido
   - Data prevista de eliminação
   - Consequências
   - Link seguro para cancelar (token de cancelamento único)
5. Durante 7 dias, o utilizador pode cancelar a qualquer momento
6. Após 7 dias, dados pessoais são eliminados (exceto registos legais/fiscais/contabilísticos)

### API

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/account/delete` | POST | Solicitar eliminação (requer autenticação) |
| `/api/account/delete` | DELETE | Cancelar eliminação (requer `?token=<cancellation_token>`) |

---

## 8. Painel de Administração

### Gestão de Utilizadores

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/admin/users` | GET | Listar utilizadores (paginado, pesquisa por email) |
| `/api/admin/users` | POST | Suspender/reativar conta (requer permissão `customers`) |

### Gestão Financeira

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/admin/financial` | GET | Relatório financeiro (receita bruta, líquida, reembolsos, taxas) |
| `/api/admin/financial` | POST | Exportar CSV |

### Estatísticas

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/admin/stats` | GET | Estatísticas globais (clientes, vendas, receita, reembolsos) |

### Modo de Manutenção

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/admin/maintenance` | GET | Consultar estado |
| `/api/admin/maintenance` | POST | Ativar/desativar + mensagem personalizada |

### Estado dos Serviços

| Endpoint | Método | Descrição |
|----------|--------|-----------|
| `/api/status` | GET | Estado de todos os serviços |
| `/api/status` | POST | Atualizar estado (serviço interno) |

---

## 9. Sistema de Notificações

### Tipos

| Tipo | Canal | Gatilho |
|------|-------|---------|
| Confirmação de compra | Email + Discord DM | Pagamento confirmado |
| Alerta de segurança | Email + Discord DM | Login suspeito, alteração de credenciais |
| Recuperação de password | Email | Pedido de reset |
| Expiração de subscrição | Email | 7/3/1 dias antes de expirar |
| Eliminação de conta | Email | Pedido + 7 dias |
| Notificação admin | Discord DM | Nova compra |

### Registo de Entrega

Todas as notificações são registadas em `email_delivery_log` e `discord_notification_log` com estado (pending/sent/failed) e mensagem de erro se aplicável.

---

## 10. Backups

### Configuração

- Backups automáticos diários da infraestrutura de dados
- Retenção de 30 dias
- Registo de execução em `backup_jobs`
- Notificações de falha via admin notifications
- Procedimento de recuperação documentado

### Verificar Plano Supabase

O plano atual do Supabase deve suportar backups automáticos. Verificar no painel do Supabase under Settings → Backups.

---

## 11. Variáveis de Ambiente Necessárias

### Site (Cloudflare Workers / wrangler.toml)

```
VITE_SUPABASE_URL=https://<project>.supabase.co
VITE_SUPABASE_PUBLISHABLE_KEY=<anon_key>
SUPABASE_SECRET_KEY=<service_role_key>
STRIPE_SECRET_KEY=<sk_live_...>
STRIPE_WEBHOOK_SECRET=<whsec_...>
RESEND_API_KEY=<re_...>
RESEND_FROM_EMAIL=OmniGhost <noreply@omnighost.store>
OMNIGHOST_SITE_URL=https://omnighost.store
OMNIGHOST_OWNER_DISCORD_ID=<discord_user_id>
WEBSITE_API_SECRET=<shared_secret_with_bot>
ADMIN_OWNER_EMAIL=<admin@example.com>
ADMIN_ENFORCE_MFA=true
TURNSTILE_SECRET_KEY=<turnstile_secret>
TURNSTILE_SITE_KEY=<turnstile_site>
DISCORD_AUTOMATION_WEBHOOK_URL=<discord_webhook>
DISCORD_AUTOMATION_SIGNING_SECRET=<signing_secret>
CRON_SECRET=<cron_secret>
```

> Todas as chaves acima (`SUPABASE_SECRET_KEY`, `STRIPE_SECRET_KEY`, `STRIPE_WEBHOOK_SECRET`, `RESEND_API_KEY`, `WEBSITE_API_SECRET`, `TURNSTILE_SECRET_KEY`, `DISCORD_AUTOMATION_SIGNING_SECRET`, `CRON_SECRET`) são **exclusivamente de backend**. Nunca devem ser incluídas no frontend, no `supabase_client.json` distribuído, nem commitadas no GitHub.

### Discord Bot (.env) — BACKEND ONLY

```
DISCORD_BOT_TOKEN=<bot_token>
DISCORD_APPLICATION_ID=<app_id>
DISCORD_AUTOMATION_SIGNING_SECRET=<signing_secret>
SUPABASE_URL=https://<project>.supabase.co
SUPABASE_SECRET_KEY=<service_role_key>
WEBSITE_API_SECRET=<shared_secret_with_site>
OMNIGHOST_OWNER_DISCORD_ID=<owner_discord_id>
OMNIGHOST_SITE_URL=https://omnighost.store
REDIS_URL=<redis_url>  # opcional
```

### App Windows (supabase_client.json) — APENAS CHAVE PÚBLICA

```json
{
  "url": "https://<project>.supabase.co",
  "anon_key": "<anon_key>"
}
```

> **Nota:** Apenas a `anon_key` (chave pública/publishable) é distribuída ao cliente. A `SUPABASE_SECRET_KEY` (service_role) nunca entra neste ficheiro nem em qualquer ficheiro distribuído ao utilizador final.

---

## 12. Segurança

### Princípios Aplicados

1. **Nenhum segredo no código distribuído**: Supabase `SUPABASE_SECRET_KEY` (service_role), `STRIPE_SECRET_KEY`, `STRIPE_WEBHOOK_SECRET`, `RESEND_API_KEY`, `DISCORD_BOT_TOKEN`, `WEBSITE_API_SECRET`, `TURNSTILE_SECRET_KEY`, `DISCORD_AUTOMATION_SIGNING_SECRET` e `CRON_SECRET` nunca estão no executável Windows, no frontend nem em `supabase_client.json`. Apenas a `anon_key` (publique) do Supabase é enviada ao cliente, conforme a arquitetura oficial do Supabase.
2. **Princípio do menor privilégio**: RLS policies restringem acesso a dados; admin roles têm permissões específicas
3. **Tokens nunca em texto simples**: Windows Credential Manager encripta tokens de sessão
4. **Passwords nunca nos logs**: Suposta pelo Supabase Auth; aplicação não loga credenciais
5. **Validação de entrada**: Todos os endpoints validam payload com Zod (site) ou tamanhos máximos (C++)
6. **Rate limiting**: Login, registo, recuperação de password têm limites por email/IP
7. **Idempotência**: Webhooks Stripe usam `event_id` único para prevenir processamento duplicado
8. **Headers de segurança**: HTTPS obrigatório, SameSite=Lax em cookies de sessão

### Endpoints Protegidos

- `/api/admin/*` — Requer autenticação admin + MFA (quando `ADMIN_ENFORCE_MFA=true`)
- `/api/account/delete` — Requer autenticação do utilizador
- `/api/status` POST — Requer autenticação de serviço

---

## 13. Ficheiros Modificados/Criados

### OmniGhost (C++)

| Ficheiro | Ação |
|----------|------|
| `src/auth/core/supabase_auth_provider.h` | Criado |
| `src/auth/core/supabase_auth_provider.cpp` | Criado |
| `src/auth/licensing/license_service.cpp` | Modificado (SupabaseAuthProvider como provider primário) |

### Site OmniGhost (TypeScript)

| Ficheiro | Ação |
|----------|------|
| `src/routes/api/account/delete.ts` | Criado |
| `src/routes/api/admin/users.ts` | Criado |
| `src/routes/api/admin/financial.ts` | Criado |
| `src/routes/api/admin/stats.ts` | Criado |
| `src/routes/api/admin/maintenance.ts` | Criado |
| `src/routes/api/status.ts` | Criado |

### Discord Bot (Node.js)

| Ficheiro | Ação |
|----------|------|
| `source/account-recovery.mjs` | Criado |
| `source/purchase-notifications.mjs` | Criado |
| `source/index.mjs` | Modificado (registo de novos sistemas) |

### Base de Dados (Supabase)

| Ficheiro | Ação |
|----------|------|
| `Discord Bot/migrations/003_account_infrastructure.sql` | Criado |
| `Discord Bot/migrations/004_rls_policies.sql` | Criado |

---

## 14. Limitações Existentes

1. **MFA não implementada**: A tarefa especifica não implementar 2FA nesta fase
2. **Verificação de email opcional**: Não é obrigatória durante o registo
3. **Renovações manuais apenas**: Não há cobranças automáticas recorrentes
4. **Códigos promocionais**: Deixados para uma fase posterior
5. **Licenças existentes**: Licenças existentes continuam a funcionar via LicenseGateway.
6. **Backups dependem do plano Supabase**: Verificar se o plano suporta backups automáticos diários

---

## 15. Tarefas Pendentes (Pós-Implementação)

1. Configurar variáveis de ambiente em produção (Cloudflare dashboard, Render.com, etc.)
2. Aplicar migrações 003 e 004 na base de dados Supabase
3. Configurar webhooks Stripe no painel da Stripe
4. Configurar OAuth2 Discord no Discord Developer Portal
5. Configurar Resend para envio de emails
6. Configurar Cloudflared para túnel seguro
7. Executar testes automatizados
8. Auditoria de segurança defensiva
9. Solicitar aprovação explícita antes de publicar em produção
10. Testes de restauro de backup

---

## 16. Procedimento de Publicação

1. Aplicar migrações de base de dados (003, 004)
2. Configurar todas as variáveis de ambiente
3. Executar testes automatizados
4. Executar auditoria de segurança
5. Validar integrações (Stripe webhooks, Discord OAuth, Supabase Auth)
6. Obter aprovação explícita para publicação
7. Publicar no canal apropriado (Development → Publish)

---

## 17. Procedimento de Recuperação

1. Backups diários retidos por 30 dias (Supabase)
2. Restaurar a partir do backup mais recente em caso de falha
3. Verificar integridade dos dados após restauro
4. Reconfigurar variáveis de ambiente se necessário
5. Validar integrações externas após restauro
