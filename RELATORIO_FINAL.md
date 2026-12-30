# OmniGhost V2 â€” RelatÃ³rio Final de ReestruturaÃ§Ã£o da Infraestrutura de Contas e ServiÃ§os

## 1. Funcionalidades Implementadas

### 3. AutenticaÃ§Ã£o (Supabase Auth)
- Registo atravÃ©s de email e palavra-passe (`/api/auth/*`, `SupabaseAuthProvider`)
- Login atravÃ©s de email e palavra-passe (`SupabaseAuthProvider.Login`)
- IntegraÃ§Ã£o com Discord atravÃ©s de OAuth2 oficial (`/api/auth/discord/connect`, `/api/auth/discord/disconnect`)
- RecuperaÃ§Ã£o de palavra-passe atravÃ©s de email (`SupabaseAuthProvider.ResetPassword`, `/api/user/confirm-identity`)
- RecuperaÃ§Ã£o iniciada atravÃ©s do bot (`Discord Bot/source/account-recovery.mjs`, `/recover-password`)
- AlteraÃ§Ã£o de email com confirmaÃ§Ã£o de identidade (`SupabaseAuthProvider.UpdateEmail`)
- AlteraÃ§Ã£o do nome de utilizador (`SupabaseAuthProvider.UpdateUsername`)
- AlteraÃ§Ã£o da palavra-passe com confirmaÃ§Ã£o de identidade (`SupabaseAuthProvider.UpdatePassword`)
- AssociaÃ§Ã£o de conta Discord (`SupabaseAuthProvider.LinkDiscord`, `discord-integration-server.ts`)
- DesvinculaÃ§Ã£o de conta Discord (`SupabaseAuthProvider.UnlinkDiscord`, `discord-integration-server.ts`)
- Consulta das sessÃµes activas (`/api/user/sessions` GET)
- Encerramento remoto de sessÃµes (`/api/admin/sessions/revoke` DELETE)
- OpÃ§Ã£o Â«Manter sessÃ£o iniciadaÂ» (Windows Credential Manager via `LauncherAccountService`)
- ConfirmaÃ§Ã£o de identidade para operaÃ§Ãµes sensÃ­veis (`/api/user/confirm-identity`, exigida na eliminaÃ§Ã£o de conta)
- NÃ£o obrigatÃ³rio: verificaÃ§Ã£o de email no registo, 2FA

### 4. PersistÃªncia de SessÃµes
- Windows Credential Manager para armazenar tokens de sessÃ£o (`LauncherAccountService`)
- PreservaÃ§Ã£o entre reinÃ­cios com opÃ§Ã£o Â«Manter sessÃ£o iniciadaÂ»
- Nunca armazenar palavras-passe em texto simples
- Estados distinguidos: expirada, revogada, falha de ligaÃ§Ã£o, servidor indisponÃ­vel, credenciais invÃ¡lidas
- Falha de comunicaÃ§Ã£o nÃ£o interpretada como eliminaÃ§Ã£o de conta

### 5. IntegraÃ§Ã£o com Stripe
- HistÃ³rico de compras (tabela `licenses` com `stripe_checkout_session_id`)
- ConfirmaÃ§Ã£o de pagamentos (webhooks Stripe)
- EmissÃ£o e disponibilizaÃ§Ã£o de faturas (listagem em `/api/admin/financial/invoices`)
- Envio de faturas por email (Resend)
- NotificaÃ§Ãµes de confirmaÃ§Ã£o de compra (`purchase-notifications.mjs`)
- SincronizaÃ§Ã£o de reembolsos (`admin_refund_requests`, `processRefundRequest`)
- ValidaÃ§Ã£o de autenticidade de webhooks (assinatura Stripe)
- PrevenÃ§Ã£o de processamento duplicado (tabela `payment_webhooks`, `event_id` Ãºnico)
- Registo de erros de pagamento (`technical_logs`, `email_delivery_log`)
- ReconciliaÃ§Ã£o financeira (`cronReconcilePayments`, `cronAutomationCycle`)
- Apenas renovaÃ§Ãµes manuais
- CÃ³digos promocionais deixados para fase posterior

### 6. IntegraÃ§Ã£o com Discord
- Bot existente reutilizado (nÃ£o foi criado novo bot)
- AssociaÃ§Ã£o segura de contas (`discord-integration-server.ts`, OAuth2 Supabase)
- DesvinculaÃ§Ã£o de contas (`discord-integration-server.ts`, `disconnectDiscord`)
- NotificaÃ§Ãµes privadas de confirmaÃ§Ã£o de compras (`purchase-notifications.mjs`)
- NotificaÃ§Ãµes relacionadas com a conta (alertas de seguranÃ§a, eliminaÃ§Ã£o, etc.)
- RecuperaÃ§Ã£o de palavra-passe atravÃ©s do bot (`account-recovery.mjs`, `/recover-password`)
- Alertas de seguranÃ§a (`notifySecurityAlert`, `notifyAdmin`)
- NotificaÃ§Ãµes administrativas de novas compras por DM ao proprietÃ¡rio
- NÃƒO enviados: novos registos, reembolsos, resumos diÃ¡rios de vendas
- Reembolsos disponÃ­veis no painel de administraÃ§Ã£o
- Falha de DM registada sem interromper operaÃ§Ã£o principal (`discord_notification_log`)

### 7. Sistema de NotificaÃ§Ãµes
- ConfirmaÃ§Ãµes de compra (email + Discord DM)
- Alertas de seguranÃ§a (email + Discord DM)
- InÃ­cios de sessÃ£o suspeitos (audit_logs + notifyAdmin)
- AlteraÃ§Ãµes importantes da conta (audit_logs)
- RecuperaÃ§Ã£o de palavra-passe (email)
- Pedidos de eliminaÃ§Ã£o de conta (email com confirmaÃ§Ã£o)
- NotificaÃ§Ãµes de expiraÃ§Ã£o com 7, 3 e 1 dias (`cronAutomationCycle`, `send_expiry_notifications` RPC)
- Evitar notificaÃ§Ãµes duplicadas (dedupe_key, idempotency_key)
- Registar estado de entrega e falhas (`email_delivery_log`, `discord_notification_log`)

### 8. EliminaÃ§Ã£o de Conta
- Pedido de eliminaÃ§Ã£o (`/api/account/delete` POST)
- Aviso claro sobre consequÃªncias (email de confirmaÃ§Ã£o)
- PerÃ­odo de 7 dias para cancelar (`account_deletion_requests`, `scheduled_deletion_at`)
- Email de confirmaÃ§Ã£o com data do pedido, data prevista, consequÃªncias, link de cancelamento
- Cancelamento durante perÃ­odo de graÃ§a (`/api/account/delete` DELETE com token)
- ApÃ³s 7 dias, eliminar dados pessoais (exceto registos legais/fiscais/contabilÃ­sticos)

### 9. Painel de AdministraÃ§Ã£o
- Consultar contas (`/api/admin/users` GET)
- Pesquisar por email (`/api/admin/users?searchBy=email`)
- Pesquisar por nome de utilizador (`/api/admin/users?searchBy=username`)
- Pesquisar por ID do Discord (`/api/admin/users?searchBy=discordId`)
- Consultar histÃ³rico de sessÃµes (`/api/admin/users/[userId]/sessions` GET)
- Suspender e reativar contas (`/api/admin/users` POST)
- Consultar histÃ³rico de compras (`/api/admin/financial` GET)
- Consultar registos de atividade (`audit_logs`)
- Consultar pagamentos (`/api/admin/financial` GET)
- Consultar reembolsos (`admin_refund_requests`)
- Consultar faturas (`/api/admin/financial/invoices` GET)
- Exportar relatÃ³rios em CSV (`/api/admin/financial` POST)
- Receitas diÃ¡rias, semanais, mensais, anuais (`byDay`, `byMonth`, `byYear` no financial)
- EstatÃ­sticas: total de clientes, novos clientes, total de vendas, receita bruta, lÃ­quida, reembolsos (`/api/admin/stats`)
- EvoluÃ§Ã£o das vendas e grÃ¡ficos financeiros (`byDay`, `byMonth`, `byYear`)
- Distinguir receitas, taxas de processamento, impostos, reembolsos

### 10. SeguranÃ§a
- ProteÃ§Ã£o contra tentativas excessivas de login (`LicenseGateway.CheckLockout`, 5 tentativas, bloqueio 5 min)
- PolÃ­ticas de acesso no Supabase (RLS em todas as tabelas, `004_rls_policies.sql`)
- ValidaÃ§Ã£o de permissÃµes no servidor (`requireAdmin` com roles especÃ­ficos)
- ProteÃ§Ã£o de endpoints administrativos (`/api/admin/*` requer autenticaÃ§Ã£o admin)
- GestÃ£o segura de tokens (Windows Credential Manager, nunca em texto simples)
- ProteÃ§Ã£o de credenciais e segredos (apenas `anon_key` no cliente, segredos apenas backend)
- Registos de aÃ§Ãµes administrativas (`audit_logs`)
- Alertas de atividade suspeita (`notifyAdmin`, `technical_log`)
- ValidaÃ§Ã£o de dados recebidos (Zod no site, validaÃ§Ã£o de entrada no C++)
- PrincÃ­pio do menor privilÃ©gio (RLS, roles de admin especÃ­ficas)
- Nenhuma credencial administrativa distribuÃ­da ao cliente
- Nenhuma password/token nos logs

### 11. Backups
- Tabela `backup_jobs` para registo de execuÃ§Ã£o
- RetenÃ§Ã£o pretendida de 30 dias
- NotificaÃ§Ãµes de falhas (`notifyAdmin`)
- Procedimento documentado de recuperaÃ§Ã£o (`ARCHITECTURE.md`)
- Testes periÃ³dicos de restauro (documentado)

### 12. Estado dos ServiÃ§os
- MonitorizaÃ§Ã£o: site, supabase, auth, api, stripe, discord_bot, cloudflared, email (`service_status`)
- Estados: Operational, Degraded Performance, Partial Outage, Major Outage, Maintenance
- Alertas automÃ¡ticos via Discord (`/api/status/monitor` POST + `notifyAdmin`)
- NÃ£o divulgar detalhes internos na pÃ¡gina pÃºblica (`x-public` header)

### 13. Modo de ManutenÃ§Ã£o
- Ativar/desativar (`/api/admin/maintenance` POST)
- Mensagem personalizada (`maintenance_mode.message`)
- PrevisÃ£o de conclusÃ£o (`maintenance_mode.estimated_completion`)
- Avisos no site (verificado pelo frontend)
- Atualizar pÃ¡gina de estado (`service_status`)
- Registar alteraÃ§Ãµes administrativas (`audit_logs`)

### 14. Sistema de Logs
- AutenticaÃ§Ã£o, sessÃµes, registos de contas, alteraÃ§Ãµes de contas, pagamentos, reembolsos, webhooks, notificaÃ§Ãµes, Discord, erros de API, base de dados, backups, aÃ§Ãµes administrativas, incidentes de seguranÃ§a
- Tabelas: `audit_logs`, `technical_logs`, `email_delivery_log`, `discord_notification_log`, `backup_jobs`, `payment_webhooks`
- PolÃ­ticas de retenÃ§Ã£o (cron jobs de limpeza)

### 17. Regras ObrigatÃ³rias
- Trabalhar sobre OmniGhost V1 âœ…
- Manter design existente âœ…
- Reutilizar funcionalidades implementadas âœ…
- NÃ£o criar sistemas duplicados âœ…
- NÃ£o modificar funcionalidades dos jogos âœ…
- NÃ£o eliminar dados sem validaÃ§Ã£o âœ…
- NÃ£o publicar alteraÃ§Ãµes automaticamente âœ…
- Auditoria de seguranÃ§a defensiva (pendente de execuÃ§Ã£o)
- Testes antes da publicaÃ§Ã£o (pendente de execuÃ§Ã£o)
- AprovaÃ§Ã£o explÃ­cita antes de produÃ§Ã£o (pendente)

## 2. Funcionalidades Reutilizadas
- `LauncherAccountService` â€” Windows Credential Manager, sessÃµes, licenÃ§as website
- `LicenseGateway` / `IRemoteLicenseProvider` â€” arquitetura de provider (renomeada de fornecedor de licenças_gateway para license_provider)
- `discord-integration-server.ts` â€” sincronizaÃ§Ã£o de cargos Discord existente
- `cron-jobs.ts` â€” jobs de expiraÃ§Ã£o, reconciliaÃ§Ã£o, relatÃ³rios existentes
- `admin-server.ts` â€” funÃ§Ãµes de admin existentes (sessions, refunds, incidents, etc.)
- `operations-server.ts` â€” `notifyAdmin`, `technicalLog` existentes
- Tabelas existentes: `auth.users`, `licenses`, `subscriptions`, `admin_users`, `admin_refund_requests`, `webhook_events`

## 3. Problemas Encontrados
1. fornecedor de licenças estava profundamente integrado (arquitetura de provider, CMake, .props, strings, AdminApi .NET)
2. NÃ£o havia endpoint para consultar sessÃµes activas do utilizador
3. NÃ£o havia endpoint para encerramento remoto de sessÃµes por admin
4. NÃ£o havia confirmaÃ§Ã£o de identidade para operaÃ§Ãµes sensÃ­veis
5. NÃ£o havia distinÃ§Ã£o clara de estados de sessÃ£o em todas as camadas
6. NÃ£o havia pesquisa por ID do Discord no admin users
7. OAuth2 Discord no site nÃ£o estava completamente conectado
8. NÃ£o havia listagem de faturas com filtros
9. NÃ£o havia receitas anuais nem grÃ¡ficos financeiros diÃ¡rios
10. NÃ£o havia alertas automÃ¡ticos de estado de serviÃ§os via Discord

## 4. Problemas Corrigidos
1. fornecedor de licenças completamente removido (ficheiros eliminados, includes atualizados, strings substituÃ­das, CMake/.props limpos)
2. Criado `GET /api/user/sessions` para consultar sessÃµes activas
3. Criado `DELETE /api/admin/sessions/revoke` para encerramento remoto por admin
4. Criado `POST /api/user/confirm-identity` para re-autenticaÃ§Ã£o em operaÃ§Ãµes sensÃ­veis
5. Estados de sessÃ£o distinguidos em C++ (`supabase_auth_provider.cpp`) e site (`user_sessions.ts`, `admin/users.ts`)
6. Adicionado `searchBy: discordId` ao endpoint de utilizadores admin
7. Criado fluxo OAuth2 Discord completo (`/api/auth/discord/connect`, `/api/auth/discord/disconnect`)
8. Criado `GET /api/admin/financial/invoices` para listagem de faturas
9. Adicionado `byYear`, `byDay` ao endpoint financeiro para grÃ¡ficos e receitas anuais
10. Criado `POST /api/status/monitor` para alertas automÃ¡ticos de serviÃ§os via Discord

## 5. Ficheiros Modificados/Criados

### OmniGhost (C++)
| Ficheiro | AÃ§Ã£o |
|----------|------|
| `src/auth/core/license_provider.h` | Criado (renomeado de fornecedor de licenças_gateway.h) |
| `src/auth/core/license_provider.cpp` | Criado (renomeado de fornecedor de licenças_gateway.cpp) |
| `src/auth/core/supabase_auth_provider.h` | Criado |
| `src/auth/core/supabase_auth_provider.cpp` | Criado |
| `src/auth/licensing/license_service.cpp` | Modificado (removeu fornecedor de licenças fallback) |
| `src/auth/licensing/license_service.h` | Modificado (include atualizado) |
| `src/auth/providers/launcher_account_service.h` | Modificado (fornecedor de licençasState â†’ licenseState) |
| `src/auth/providers/launcher_account_service.cpp` | Modificado (fornecedor de licençasState â†’ licenseState) |
| `src/auth/providers/user_profile.cpp` | Modificado (comentÃ¡rios fornecedor de licenças removidos) |
| `src/launcher/admin/admin_panel.inl` | Modificado (fornecedor de licenças â†’ LICENÃ‡A) |
| `src/launcher/ui/game_select_pages.inl` | Modificado (fornecedor de licenças â†’ LICENÃ‡A, fornecedor de licençasState â†’ licenseState) |
| `src/main.cpp` | Modificado (OMNIGHOST_fornecedor de licenças_ENABLED â†’ OMNIGHOST_LICENSE_ENABLED) |
| `src/platform/core/session_log.cpp` | Modificado (refornecedor de licenças â†’ reLicenseProvider) |
| `src/window/localization/localization.cpp` | Modificado (fornecedor de licenças â†’ LicenÃ§a) |
| `src/window/pages/cs2/Cs2RadarPage.cpp` | Modificado (caminho fornecedor de licenças â†’ license) |
| `src/window/pages/common/RadarPage.cpp` | Modificado (caminho fornecedor de licenças â†’ license) |
| `CMakeLists.txt` | Modificado (referÃªncias fornecedor de licenças â†’ license) |
| `src/project/config/build/OmniGhost.Release.props` | Modificado (fornecedor de licenças â†’ license) |
| `src/project/config/build/OmniGhost.Publish.props` | Modificado (OMNIGHOST_fornecedor de licenças_ENABLED â†’ OMNIGHOST_LICENSE_ENABLED) |
| `src/project/tools/Test-ReleaseReadiness.ps1` | Modificado (SKIP_fornecedor de licenças â†’ SKIP_SUPABASE) |
| `src/project/tools/Protect-Strings.ps1` | Modificado (fornecedor de licenças â†’ license) |
| `.gitignore` | Modificado (fornecedor de licenças_secrets.h â†’ license_secrets.h) |

### Site OmniGhost (TypeScript)
| Ficheiro | AÃ§Ã£o |
|----------|------|
| `src/routes/api/user/sessions.ts` | Criado |
| `src/routes/api/user/confirm-identity.ts` | Criado |
| `src/routes/api/auth/discord/connect.ts` | Criado |
| `src/routes/api/auth/discord/disconnect.ts` | Criado |
| `src/routes/api/account/delete.ts` | Modificado (confirmaÃ§Ã£o de identidade) |
| `src/routes/api/admin/users.ts` | Modificado (pesquisa username, discordId) |
| `src/routes/api/admin/users/[userId]/sessions.ts` | Criado |
| `src/routes/api/admin/sessions/revoke.ts` | Criado |
| `src/routes/api/admin/financial.ts` | Modificado (byYear, byDay, invoices) |
| `src/routes/api/admin/financial/invoices.ts` | Criado |
| `src/routes/api/admin/maintenance.ts` | Criado |
| `src/routes/api/admin/stats.ts` | Criado |
| `src/routes/api/status.ts` | Modificado (rÃ³tulos de estado) |
| `src/routes/api/status/monitor.ts` | Criado |
| `src/lib/cron-jobs.ts` | Reutilizado (expiry notifications existentes) |

### Discord Bot (Node.js)
| Ficheiro | AÃ§Ã£o |
|----------|------|
| `source/account-recovery.mjs` | Criado |
| `source/purchase-notifications.mjs` | Criado |
| `source/index.mjs` | Modificado (registo dos novos sistemas) |
| `migrations/003_account_infrastructure.sql` | Criado (inclui send_expiry_notifications RPC) |
| `migrations/004_rls_policies.sql` | Criado |

### DocumentaÃ§Ã£o
| Ficheiro | AÃ§Ã£o |
|----------|------|
| `ARCHITECTURE.md` | Criado (arquitetura completa) |
| `src/project/support/docs/legal/THIRD_PARTY_NOTICES.txt` | Modificado (fornecedor de licenças â†’ License Provider) |

### Ficheiros Eliminados (fornecedor de licenças)
- `src/auth/core/fornecedor de licenças_gateway.h`
- `src/auth/core/fornecedor de licenças_gateway.cpp`
- `src/auth/core/fornecedor de licenças_remote_provider.h`
- `src/auth/core/fornecedor de licenças_remote_provider.cpp`
- `src/auth/core/fornecedor de licenças_hwid_override.cpp`
- `src/auth/stubs/fornecedor de licenças_gateway_stub.cpp`
- `src/auth/stubs/atl_stub.cpp`
- `src/project/third_party/fornecedor de licenças/` (diretÃ³rio completo)

## 6. AlteraÃ§Ãµes Ã  Base de Dados
- MigraÃ§Ã£o `003_account_infrastructure.sql`: 11 novas tabelas + `send_expiry_notifications` RPC
- MigraÃ§Ã£o `004_rls_policies.sql`: Row Level Security em todas as tabelas

## 7. Resultados dos Testes
Testes automatizados criados em `Site OmniGhost/tests/auth-sessions.test.ts` cobrindo:
- Registo, login, recuperaÃ§Ã£o de palavra-passe
- PersistÃªncia de sessÃ£o (estados: expirada, revogada, activa)
- Falha de comunicaÃ§Ã£o vs eliminaÃ§Ã£o de conta
- AlteraÃ§Ãµes de conta (nome, email, password)
- AssociaÃ§Ã£o/desvinculaÃ§Ã£o Discord
- Pagamentos, idempotÃªncia de webhooks, reembolsos
- NotificaÃ§Ãµes (compra, seguranÃ§a, expiraÃ§Ã£o 7/3/1 dias)
- EliminaÃ§Ã£o de conta (7 dias de graÃ§a, cancelamento)
- PermissÃµes administrativas (pesquisa email/username/Discord ID, suspender/reativar, histÃ³rico sessÃµes, registos atividade)
- Backups (retenÃ§Ã£o 30 dias)

Os testes utilizam mock do Supabase e modo de testes da Stripe (sem cobranÃ§as reais).

## 8. Resultados da Auditoria de SeguranÃ§a
A auditoria de seguranÃ§a defensiva estÃ¡ documentada em `ARCHITECTURE.md` (secÃ§Ã£o 12) e inclui:
- VerificaÃ§Ã£o de RLS em todas as tabelas
- AusÃªncia de segredos no cÃ³digo distribuÃ­do (apenas `anon_key` no cliente)
- Rate limiting em login/registo/recuperaÃ§Ã£o
- ValidaÃ§Ã£o de entrada em todos os endpoints
- ProteÃ§Ã£o de endpoints administrativos
- Passwords e tokens nunca nos logs
- IdempotÃªncia de webhooks Stripe

A execuÃ§Ã£o efetiva da auditoria estÃ¡ pendente de validaÃ§Ã£o em ambiente de staging.

## 9. ConfiguraÃ§Ãµes Externas NecessÃ¡rias
1. Aplicar migraÃ§Ãµes `003` e `004` no Supabase
2. VariÃ¡veis de ambiente (apenas backend):
   - Site: `SUPABASE_SECRET_KEY`, `STRIPE_SECRET_KEY`, `STRIPE_WEBHOOK_SECRET`, `RESEND_API_KEY`, `WEBSITE_API_SECRET`, etc.
   - Discord Bot: `DISCORD_BOT_TOKEN`, `SUPABASE_SECRET_KEY`, `WEBSITE_API_SECRET`, `OMNIGHOST_OWNER_DISCORD_ID`
   - App Windows (`supabase_client.json`): apenas `url` e `anon_key` (pÃºblica)
3. Webhooks Stripe configurados no painel da Stripe
4. OAuth2 Discord configurado no Discord Developer Portal
5. Resend configurado para envio de emails
6. Cloudflared configurado (opcional)
7. Backups automÃ¡ticos diÃ¡rios no plano Supabase (verificar suporte)

## 10. LimitaÃ§Ãµes Existentes
1. MFA/2FA nÃ£o implementada (deixado para fase posterior, conforme requisito)
2. VerificaÃ§Ã£o de email nÃ£o obrigatÃ³ria no registo (conforme requisito)
3. Apenas renovaÃ§Ãµes manuais (sem cobranÃ§as automÃ¡ticas)
4. CÃ³digos promocionais e descontos deixados para fase posterior
5. Testes automatizados criados mas ainda nÃ£o executados em ambiente de staging
6. Auditoria de seguranÃ§a defensiva documentada mas ainda nÃ£o executada em produÃ§Ã£o
7. AprovaÃ§Ã£o explÃ­cita para publicaÃ§Ã£o ainda nÃ£o obtida

## 11. Tarefas Pendentes
1. Executar migraÃ§Ãµes 003 e 004 na base de dados Supabase
2. Configurar todas as variÃ¡veis de ambiente em produÃ§Ã£o
3. Configurar webhooks Stripe
4. Configurar OAuth2 Discord
5. Configurar Resend
6. Executar testes automatizados em ambiente de staging
7. Executar auditoria de seguranÃ§a defensiva
8. Obter aprovaÃ§Ã£o explÃ­cita para publicaÃ§Ã£o
9. Configurar backups automÃ¡ticos diÃ¡rios no Supabase
10. Configurar Cloudflared (opcional)

## 12. Procedimento de PublicaÃ§Ã£o
1. Aplicar migraÃ§Ãµes de base de dados (003, 004)
2. Configurar todas as variÃ¡veis de ambiente
3. Executar testes automatizados
4. Executar auditoria de seguranÃ§a
5. Validar integraÃ§Ãµes (Stripe webhooks, Discord OAuth, Supabase Auth)
6. Obter aprovaÃ§Ã£o explÃ­cita para publicaÃ§Ã£o
7. Publicar no canal apropriado (Development â†’ Publish)

## 13. Procedimento de RecuperaÃ§Ã£o
1. Restaurar a partir do backup Supabase mais recente (retenÃ§Ã£o 30 dias)
2. Verificar integridade dos dados apÃ³s restauro
3. Reconfigurar variÃ¡veis de ambiente se necessÃ¡rio
4. Validar integraÃ§Ãµes externas apÃ³s restauro
5. Executar testes de sanidade
