# OmniGhost

Framework externo de overlay DMA (Direct Memory Access) para Windows, escrito em C++20 com CMake. Suporta CS2, Warzone, Fortnite, Apex, Rust, RobRun e FiveM com ESP, aimbot, controle de recuo (RCS), pipeline de ossos/visibilidade, radar web e leitura de memória via hardware DMA (LeechCore / MemProcFS).

## Estrutura

```
OmniGhost/
├── build.bat              # Wrapper de build CMake (Debug/Release/Development/Publish)
├── CMakeLists.txt         # Build raiz (FetchContent, sem vcpkg)
├── CMakePresets.json      # Presets CMake por configuração
├── src/                   # Todo o código-fonte
│   ├── auth/              # Autenticação e licenciamento (KeyAuth)
│   ├── launcher/          # UI do lançador de jogos
│   ├── config/            # Gerenciamento de configuração
│   ├── games/             # Módulos específicos por jogo (Cs2, Warzone, Fortnite, Apex, Rust, RobRun, Fivem)
│   ├── kmbox/             # Dispositivo Kmbox (rede)
│   ├── makcu/             # Dispositivo MAKCU (serial)
│   ├── math/              # Utilitários matemáticos
│   ├── platform/          # Abstração de plataforma (memória, janela, soquetes)
│   ├── updater/           # Auto-updater via GitHub Releases
│   └── window/            # Overlay ImGui (DX11)
├── src/project/
│   ├── data/              # Offsets JSON por jogo (cs2_offsets.json, etc.)
│   ├── config/release/    # Versões, notas de release, development-version.txt
│   ├── tools/             # Scripts PowerShell de build, validação e publicação
│   └── resources/         # Recursos (ícone, app.rc)
├── .gitignore
├── .pre-commit-config.yaml
└── README.md
```

## Build rápido

```bat
rem Build Release (local, beta)
build.bat Release

rem Build Publish (estável, publica no GitHub)
build.bat Publish

rem Build Development (canal privado)
build.bat Development

rem Apenas compilar, sem preparar release
build.bat Release compile-only
```

## Configuração obrigatória antes do primeiro build

### 1. Credenciais KeyAuth (`src/auth/keyauth_secrets.h`)

O arquivo `src/auth/keyauth_secrets.h` está gitignorado. Crie-o com as credenciais da sua conta KeyAuth:

```cpp
#pragma once
#ifndef OMNIGHOST_KEYAUTH_APP
#define OMNIGHOST_KEYAUTH_APP    "seu_app_name"
#endif
#ifndef OMNIGHOST_KEYAUTH_OWNERID
#define OMNIGHOST_KEYAUTH_OWNERID "seu_owner_id"
#endif
```

Sem este arquivo, builds `Publish` e `Development` falham com `#error` no KeyAuth provider.

### 2. Versão Development (`src/project/config/release/development-version.txt`)

Já incluído no repositório (`3.0.0-dev.1`). Edite se necessário para builds de desenvolvimento.

### 3. Dependências DMA e cloudflared

O `build.bat` verifica e atualiza automaticamente:
- LeechCore / MemProcFS (`Update-DmaDependencies.ps1`)
- cloudflared (`Update-Cloudflared.ps1 -EnsureLatest`)

## Versão

Versão atual: **3.0.0** (tag `v3.0.0`).

Historico de tags: `v1.5.0` → `v1.5.6` → `v3.0.0`.

## Licença

Projeto privado. Todos os direitos reservados.
