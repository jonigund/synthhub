# Synth Hub

![Synth Hub](assets/brand/logo-dark-background.svg)

Os firmwares do teclado **M-VAVE SMK-37** rodando como aplicativo, no Linux, no Android e no macOS. Escolha um instrumento, toque e troque de som na hora com o Modo Live.

**Pensado para o SMK-37, aberto a qualquer controlador MIDI.** Com o SMK-37, teclas, pads, knobs e faders já vêm ligados. Com outro controlador, as notas tocam direto e você ensina ao app os knobs, faders e pads que tiver.

![O Atelier aberto no computador](web/site/imagens/app-atelier.webp)

![Modo Live no Android, com oito sons nos pads](web/site/imagens/live-2.webp)

> **Em desenvolvimento (versão 0.4.0).** Já usado com um SMK-37 de verdade e já roda no Mac (Apple Silicon).

## O que ele faz

- **O painel do SMK-37 na tela:** display, 37 teclas, 16 pads, 8 knobs, 4 faders, 2 rodas e 18 botões. Cada firmware usa o próprio código de som e desenha a própria tela.
- **Qualquer controlador MIDI:** o SMK-37 é reconhecido sozinho; nos outros, segure um controle na tela, mexa no do aparelho e o app aprende. O mapeamento é guardado por firmware.
- **Modo Live:** 64 sons em 8 bancos, trocados pelos 16 pads, misturando qualquer instrumento. Entre instrumentos diferentes, a nota presa continua soando enquanto o som novo entra. Guarda também os ajustes que você não salvou.
- **Android tocado pelo teclado:** ligue o SMK-37, ou outro controlador MIDI, ao celular por USB e toque os instrumentos do app. Já testado com o aparelho de verdade.
- **Bibliotecas SF2:** toque seus próprios arquivos SoundFont 2. Nenhum acompanha o app.
- **Firmwares extras:** no Linux e no macOS, instale e remova outros firmwares em pacotes assinados `.shfw`.

## Instrumentos

| Instrumento | O que é | Linux e macOS |
| --- | --- | --- |
| Atelier | Piano, sinos, pads e cordas; síntese original do projeto | no app |
| Biblioteca | Tocador de arquivos SF2 | no app |
| [FoMni](https://github.com/genkigenki/fm1-fomni) | Acordes nas teclas pretas, cordas nas brancas e ritmos | no app |
| [Jr-106](https://github.com/fabiolopesmusic/Jr-106) | Polifônico de 6 vozes no estilo do Juno-106 | no app |
| [OberVave](https://github.com/zvenson/obervave) | Polifônico analógico de 8 vozes com sequenciador | no app |
| [S1VAVE](https://github.com/AndrewGG88/S1Vave) | Analógico de 8 vozes com duas trilhas | no app |
| [Skiff](https://github.com/illuminus5/skiff) | Groovebox de seis pistas | no app |
| [SMKSYNTH](https://github.com/4t59m4f784-creator/SMKSYNTH) | Multitimbral de 4 partes com sequenciador | no app |
| [Snoop37](https://github.com/genkigenki/sloop-fm1) | Groovebox: 3 faixas de synth e bateria | no app |
| [FMEL-1](https://github.com/AntonioAltea/fmel-1) | Fitas de Mellotron com efeitos | no app, só em teste |
| [FMini-1](https://github.com/ruppert/fmini-1) | Emulação do Minimoog Model D | pacote |
| [X0X](https://github.com/genkigenki/fm1-x0x) | Groovebox 909/808/303 | pacote |
| [ZEN-1](https://github.com/genkigenki/zen-1) | Cenas ambientais e koto | pacote |
| [SMKTRON](https://github.com/4t59m4f784-creator/SMKTRON) | Mellotron lo-fi | pacote, só em teste |

No Android todos vêm dentro do app. **FMEL-1 e SMKTRON usam gravações de uso não comercial**: só entram nos builds de teste e nunca podem ir para uma loja ou versão de produção.

## Usar

### Linux e macOS

- Escolha o instrumento na fileira de cima e toque no painel.
- **Enviar para o Live** guarda o som atual numa posição da grade; **Modo Live** abre a grade.
- Para ensinar um controle, conecte o teclado MIDI, segure o controle na tela por meio segundo e mexa no do teclado. **Editar mapeamento** mostra e apaga o que foi ensinado.
- A engrenagem abre os ajustes: Áudio, Controlador, Mapeamento, Bibliotecas, Sobre e Firmwares.
- No Linux, instale o `.deb` ou abra o AppImage. No Mac, gere o app com `scripts/package_macos.sh --producao` (veja [Compilar](#compilar)).

### Android

O app pede Android 12 ou mais novo e tem interface própria, feita para o toque. Deslize o palco para trocar de instrumento, arraste na tela do sintetizador para ajustar o som e toque por teclas, escala, acordes ou pads.

## Compilar

O projeto usa C++20, JUCE 8, CMake (3.22 ou mais novo) e Ninja. Os firmwares são submódulos, e alguns têm outros dentro:

```sh
git clone --recursive https://github.com/jonigund/synthhub.git
```

Os geradores de telas e tabelas precisam de Python 3 com `Pillow`, `numpy` e `lz4`. No Debian e no Ubuntu:

```sh
sudo apt install build-essential cmake ninja-build clang-format pkg-config \
  libasound2-dev libfreetype6-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxcursor-dev libxcomposite-dev libgtk-3-dev libgl1-mesa-dev libwebkit2gtk-4.1-dev
```

| Para | Comando |
| --- | --- |
| Compilar, testar e conferir o código | `scripts/check.sh` |
| Gerar `.deb` e AppImage | `scripts/package_linux.sh` |
| Gerar o APK (requer SDK e NDK do Android) | `scripts/package_android.sh` |
| Gerar o app e o `.dmg`, no próprio Mac (Apple Silicon, macOS 13 ou mais novo) | `scripts/package_macos.sh` |
| Gerar pacotes `.shfw` de teste | `scripts/package_test_packs.sh <pasta-de-build> [saída]` |

Os instaladores saem em `dist/`. Por padrão são builds de teste; `--producao` deixa de fora o material não comercial. No Linux, os pacotes `.shfw` só são aceitos se o app for gerado com a chave pública deles (`PACK_KEY_ID` e `PACK_PUBLIC_KEY`).

Para trabalhar numa parte só:

```sh
cmake --build build --target test_firmware
build/tests/test_firmware "[rodas]"
```

## Como o código está organizado

| Pasta | Conteúdo |
| --- | --- |
| `src/firmware` | Cada firmware e a ponte que o faz rodar no app |
| `src/vboard` | O SMK-37 virtual: display, teclas, pads, knobs e luzes |
| `src/app`, `src/ui` | Aplicativo e interface do computador |
| `src/live` | Motor do Modo Live |
| `src/packs` | Instalação e verificação dos pacotes `.shfw` |
| `src/audio`, `src/midi`, `src/sf2`, `src/dsp` | Som, MIDI, SoundFont e síntese |
| `android` | App Android (Kotlin e Jetpack Compose) sobre o mesmo motor |
| `third_party` | JUCE, Catch2 e os firmwares originais, sem alterações |
| `web` | Site do projeto e simulador que roda no navegador |
| `tests` | Testes com Catch2, uma pasta por módulo |

**Módulo novo:** crie `src/<modulo>/CMakeLists.txt` com uma biblioteca estática `cartucho_<modulo>`; o CMake a encontra sozinho. Os `.cpp` em `tests/<modulo>/` viram o executável `test_<modulo>`. Ligue os módulos a `cartucho_juce`, que compila o JUCE uma única vez.

O projeto se chamava Cartucho, e esse nome continua em partes internas do código (`cartucho`) e nos identificadores de arquivos (`cartucho.*/1`).

## Licença

Copyright (C) 2026 jonigund e colaboradores do Synth Hub.

O Synth Hub é software livre: você pode redistribuí-lo e modificá-lo sob a [GNU Affero General Public License, somente a versão 3](LICENSE). É distribuído SEM NENHUMA GARANTIA. Cada firmware mantém a licença e os créditos de quem o criou: quase todos são GPL-3.0, e alguns arquivos do FoMni são MPL-2.0. O inventário está em [licencas/LICENCAS.md](licencas/LICENCAS.md) e sai de uma fonte só, [licencas/creditos.json](licencas/creditos.json), que também alimenta a tela Sobre dos apps e o site.

O projeto é independente, sem ligação com a M-VAVE nem com as outras marcas citadas.

Desenvolvido com a ajuda de inteligência artificial, com direção e testes de uma pessoa.
