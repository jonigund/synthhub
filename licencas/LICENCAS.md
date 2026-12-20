# Licenças e créditos do Synth Hub

Conferido em 2026-12-20 contra os arquivos de licença de cada projeto em `third_party/`. Este documento descreve
fatos e pontos de atenção; não é parecer jurídico.

## 1. Licença do app

O código próprio do Synth Hub é **AGPL-3.0, somente a versão 3** ([`LICENSE`](../LICENSE)). Os firmwares incluídos **continuam sob a
licença de quem os criou**: a GPL-3.0 (seção 13) e a MPL-2.0 permitem a combinação, mas não viram AGPL. Quem
distribuir o app, inclusive pelo simulador do site, precisa oferecer o código-fonte correspondente de todas as partes.

- **Código-fonte:** <https://github.com/jonigund/synthhub>, com os firmwares como submódulos fixados em um commit.
  O endereço aparece na tela Sobre e vem da opção `CARTUCHO_SOURCE_URL` do CMake.
- **Textos completos das licenças:** `assets/licencas/textos.txt` acompanha todos os instaladores e o site
  (`licencas.txt`). No Android, abre em Ajustes, Sobre. Sai de `scripts/gera_textos_licencas.py`, que lê os arquivos
  dos próprios projetos.

## 2. Marcas

M-VAVE, SMK-37, Roland, Juno, Minimoog, Mellotron e os demais nomes pertencem aos seus donos e aparecem só para dizer
o que cada instrumento é ou no que se inspira. O Synth Hub é independente: não tem ligação com essas empresas nem
apoio delas. O mesmo vale para os autores dos firmwares, que não endossam este app.

## 3. Componentes e créditos

A lista abaixo é gerada de [`creditos.json`](creditos.json), a mesma fonte das telas Sobre (computador e Android) e do
site. Para mudar algo, edite o JSON e rode `python3 scripts/gera_creditos.py`.

<!-- creditos: inicio (gerado por scripts/gera_creditos.py) -->
### O aplicativo

| Componente | Versão | Licença | Créditos |
| --- | --- | --- | --- |
| [Synth Hub](https://github.com/jonigund/synthhub) | a do app | AGPL-3.0 (somente a versão 3) | Copyright (C) 2026 jonigund e colaboradores do Synth Hub. Software livre, sem garantia. Cada firmware continua sob a licença de quem o criou. |
| Marcas e independência | – | Nomes usados só para identificar | O Synth Hub é um projeto independente, sem ligação com as empresas citadas nem apoio delas. M-VAVE, SMK-37, MKE-P37 e FM-1 são marcas da Shenzhen Sincoo Technology. Roland, Juno, AIRA, S-1, SH-101, TR-808, TR-909 e TB-303 são marcas da Roland Corporation. Minimoog, Mellotron, Oberheim, OB-X, OB-8, Omnichord (Suzuki), DX7 (Yamaha) e os demais nomes pertencem aos seus donos. Felucca e Hügelton Instruments são nomes da Hügelton Instruments. |
| [Firmwares modificados](https://github.com/jonigund/synthhub/tree/main/src/firmware) | – | Aviso pedido pela GPL-3.0, seção 5 | Todos os firmwares abaixo, menos o Atelier, são obras de outras pessoas, modificadas pelo Synth Hub em 2026 para rodar fora do aparelho: entrada, tela, memória e som passam por uma ponte própria. As mudanças de cada um estão em src/firmware, no código-fonte. Não são distribuições oficiais, e os autores não endossam este app. |
| [Atelier](https://github.com/jonigund/synthhub) | 1.0.0 | AGPL-3.0 (somente a versão 3) | Instrumento original do Synth Hub. Síntese própria, sem samples nem código de terceiros. |

### Os instrumentos

| Componente | Versão | Licença | Créditos |
| --- | --- | --- | --- |
| [Erik37](https://github.com/genkigenki/erik37) | 1.3 | MPL-2.0 | Copyright (C) 2026 M. Geisler (genkigenki/makkuro). Base fm1-base (MPL-2.0): Leo Kuroshita, Charles Vestal e keremimo. Piano Salamander e fontes têm licença própria, abaixo. |
| [FMini-1](https://github.com/ruppert/fmini-1) | 2.6.0 | GPL-3.0 (somente a versão 3) | Autor: Guilherme Ruppert, com base no Felucca de Leo Kuroshita / Hügelton Instruments. Calibração do filtro a partir do CA-72, de idlefoundry. Segundo núcleo: X0X (charlesvestal), Melodee (keremimo) e Jangada (zednaked). Placa SMK-37: M. Geisler (genkigenki/makkuro). Painel do emulador: Felucca SMK, de Chance Roth. Felucca-Engines e Fukiai MIT; DaisySP e Rings MIT; msfa Apache-2.0; Inter Tight SIL OFL 1.1; Hügelton Sample Pack GPL-3.0. O Synth Hub retira a tela de abertura e os banners da marca. |
| [FoMni](https://github.com/genkigenki/fm1-fomni) | 0.4.1 | GPL-3.0 (somente a versão 3) | Autor: Charles Vestal, sobre a plataforma do X0X e do Felucca (Leo Kuroshita / Hügelton Instruments). Placa SMK-37: M. Geisler (genkigenki/makkuro). Ritmos, ondas e baterias do Chordian, de Jan125 (CC0 1.0). Leitor de tela e memória do fm1-base, de Charles Vestal e Laurens (MPL-2.0). Fontes Barlow Semi Condensed e Terminus SIL OFL 1.1. |
| [Jr-106](https://github.com/fabiolopesmusic/Jr-106) | 0.7 | GPL-3.0 (somente a versão 3) | Copyright (C) 2026 Fabio Lopes Music (FLM Firmware Lab). Voz, chorus e timbres a partir do Ultramaster KR-106, de Karl LaRocca e David Mansfield (GPL-3.0). Plataforma Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. Placa SMK-37: M. Geisler (genkigenki/makkuro). Felucca-Engines, Fukiai, DaisySP e Rings MIT; msfa Apache-2.0; fontes Inter Tight, Rajdhani e Unbounded SIL OFL 1.1; amostras CC0. Versão modificada pelo Synth Hub: o K5 é o volume geral e a saída não passa pelo limitador. |
| [OberVave](https://github.com/zvenson/obervave) | 3.8 | GPL-3.0 (somente a versão 3) | Copyright (C) 2026 zvenson. Plataforma Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. Segundo núcleo: Charles Vestal, Kerem Kilic (keremimo) e Andre Rezemini. Placa SMK-37: M. Geisler (genkigenki/makkuro). Espelho de tela MIT: Patrick F. Kellogg. Fonte Terminus SIL OFL 1.1. |
| [S1VAVE](https://github.com/AndrewGG88/S1Vave) | 2.0.1 | GPL-3.0 (somente a versão 3) | Autor original: Andrew GG, a partir do OberVave de zvenson. Plataforma Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. Acréscimos de isod89. Placa SMK-37: M. Geisler (genkigenki/makkuro). Fonte Terminus SIL OFL 1.1. Versão modificada pelo Synth Hub: o logo, a tela de abertura e a identidade visual do autor, com direitos reservados, foram retirados como pede o TRADEMARK.md. Não é uma distribuição oficial nem endossada pelo autor. |
| [Skiff](https://github.com/illuminus5/skiff) | 2.1.1 | GPL-3.0 (somente a versão 3) | Copyright (C) 2026 illuminus5 (Skiff) e Leo Kuroshita, Hügelton Instruments (Felucca). Placa SMK-37: M. Geisler (genkigenki/makkuro). DRUM-X: Juan Ignacio Antonucci (JIANT). Loops BREAK e FUNK do projeto Skiff, recortados de baterias geradas com o modelo YuE2. DaisySP, Rings e Fukiai MIT; msfa Apache-2.0; fontes Barlow Condensed e Inter Tight SIL OFL 1.1; amostras CC0; Hügelton Sample Pack GPL-3.0. |
| [SMKSYNTH](https://github.com/4t59m4f784-creator/SMKSYNTH) | 1.3.1 | GPL-3.0 (somente a versão 3) | Direção, sons e validação: Marcus Padrini. Motor OberVave: zvenson. DRUM-X: Juan Ignacio Antonucci (JIANT) e colaboradores. Supersaw a partir do Clipper, de 3dSam. Plataforma Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. Placa SMK-37: M. Geisler (genkigenki/makkuro). Fonte Terminus SIL OFL 1.1. O Synth Hub não inclui o logo nem a tela de abertura originais, por não terem licença de redistribuição identificada. |
| [Snoop37](https://github.com/genkigenki/sloop-fm1) | 2.7.2 | GPL-3.0 (somente a versão 3) | Snoop37 e placa SMK-37: M. Geisler (genkigenki/makkuro). SLOOP: isod89. Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. Fonte Terminus SIL OFL 1.1. Os ícones e o Hügelton Sample Pack do Felucca, com direitos reservados, não entram no app. |
| [X0X](https://github.com/genkigenki/fm1-x0x) | SMK-37 v0.2 | GPL-3.0 (somente a versão 3) | Autor: Charles Vestal, com base no Felucca de Leo Kuroshita / Hügelton Instruments. Placa SMK-37: M. Geisler (genkigenki/makkuro). 909: 9W9 (athousanddetails) e ER-99 (Matthew Cieplak), com as amostras de pratos sob GPL-3.0. 808: 8W8 (athousanddetails) e sc808 (Yoshinosuke Horiuchi e Sam Aaron). 303: Open303 de Robin Schmidt (MIT), jc303 (midilab) e dm-Rat (Dave Mollen). TB-3PO: Phazerville Hemisphere Suite (djphazer e colaboradores). Breaks: BB Gen, de mestela, usado com permissão. Fontes Barlow Semi Condensed e Terminus SIL OFL 1.1. |
| [ZEN-1](https://github.com/genkigenki/zen-1) | 1.0.2 | GPL-3.0 (somente a versão 3) | Publicado por AceyPrime e genkigenki. Instrumento FuMi-1: cartesive. FoMni e reverb: Charles Vestal. Plataforma Felucca: Leo Kuroshita / Hügelton Instruments, por meio do X0X. msfa Apache-2.0 (Google e Pascal Gauthier). Gravações CC0 do Freesound: BurghRecords, Anya_Media, Defelozedd94, shaunhillyard, warukunai, afleetingspeck, Breviceps e thegoosington. Lua: NASA Scientific Visualization Studio, domínio público. Fontes Barlow Semi Condensed, Terminus e Noto Sans CJK SIL OFL 1.1. |
| [FMEL-1](https://github.com/AntonioAltea/fmel-1) | 1.3 | Código GPL-3.0-only; gravações e desenhos com termos próprios · SÓ EM TESTE · uso não comercial | Motor e efeitos: AntonioAltea, a partir do Dinghy de zvenson. Fitas de Mellotron M400S gravadas por Bernie Kornowicz (Taijiguy): uso livre, proibido em software comercial ou com fins lucrativos. Desenhos de Javi, usados com permissão dada ao FMEL-1, fora da GPL. Piano: VCSL, Versilian Studios (CC0). Placa SMK-37: M. Geisler (genkigenki/makkuro). Plataforma Felucca: Leo Kuroshita (@kurogedelic), Hügelton Instruments. SLOOP: isod89. Fonte Terminus SIL OFL 1.1. |
| [SMKTRON](https://github.com/4t59m4f784-creator/SMKTRON) | 0.3.0-ml1 | Código GPL-3.0-only; gravações com termos próprios · SÓ EM TESTE · uso não comercial | FLUTE, CHOIR, CELLO e VIOLINS são gravações de Mellotron de Bernie Kornowicz (Taijiguy); VIOLINS usa MkII Violins.zip, obtido no Leisureland.us pelo Internet Archive. Em 4 de maio de 2021, o autor declarou permitir o uso, menos em software comercial com fins lucrativos; não se afirma domínio público nem licença Creative Commons. Seleção, preparação e loops: projeto SMKTRON. Motor e efeitos: FMEL-1, de AntonioAltea, com adaptações de M. Geisler (genkigenki/makkuro); Dinghy e reverb do OberVave: zvenson; Felucca: Leo Kuroshita / Hügelton Instruments; SLOOP: isod89. |

### O que vem dentro dos instrumentos

| Componente | Versão | Licença | Créditos |
| --- | --- | --- | --- |
| [Piano do Erik37](https://creativecommons.org/licenses/by/3.0/) | banco erik37.bank | CC BY 3.0 | Piano samples: "Salamander Grand Piano V3" by Alexander Holm, CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/), resampled, trimmed, looped and compressed for Erik37. |
| Fontes do Erik37 | Cinzel, Libre Caslon Text | SIL Open Font License 1.1 | The Cinzel Project Authors; The Libre Caslon Text Project Authors. |
| [CrispyZebra](https://github.com/hugelton/CrispyZebra) | motor PHASE | GPL-3.0 | Leo Kuroshita / Hügelton Instruments. Formas de onda do motor PHASE do Snoop37 e de outros firmwares da família Felucca. |
| [msfa](https://github.com/asb2m10/dexed) | motor FM6 | Apache-2.0 | Copyright 2012 Google Inc.; 2016–2025 Pascal Gauthier, a partir do Dexed. Port para inteiros: Leo Kuroshita. |
| [DaisySP e Rings](https://github.com/electro-smith/DaisySP) | motor PHYS | MIT | Electrosmith, Corp e Emilie Gillet. Port para ponto fixo: Leo Kuroshita. |
| [Amostras CC0](https://github.com/sgossner/VCSL) | VSCO-2 CE, VCSL, Sonic Pi | CC0 1.0 | Versilian Studios / Sam Gossner (VSCO-2 Community Edition e VCSL) e o projeto Sonic Pi (sons do freesound.org). |
| Terminus | fonte de tela | SIL Open Font License 1.1 | Copyright (C) Dimitar Toshkov Zhekov. |
| Barlow | Barlow Condensed e Semi Condensed | SIL Open Font License 1.1 | The Barlow Project Authors. Fonte de tela do Skiff, X0X, FoMni e ZEN-1. |
| [Felucca-Engines e Fukiai](https://github.com/hugelton/Felucca-Engines) | motores e ícones | MIT | Leo Kuroshita / Hügelton Instruments. |
| [klattsch](https://github.com/tgies/klattsch) | referência do motor VOICE | MIT | Tony Gies. Usado pelos autores do Felucca como referência de projeto, sem código copiado. |

### Bibliotecas e fontes

| Componente | Versão | Licença | Créditos |
| --- | --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE) | 8.0.9 | AGPLv3 ou licença comercial (usado: AGPLv3) | Copyright (c) Raw Material Software Limited. Áudio, MIDI e interface. Traz zlib, libpng, jpeglib (em parte baseado no trabalho do Independent JPEG Group), FLAC e Ogg Vorbis (Xiph.Org), LV2, HarfBuzz e SheenBidi, cada um com licença própria. |
| [Monocypher](https://monocypher.org) | 4.0.2 | BSD-2-Clause ou CC0 1.0 | Copyright (c) 2017-2023 Loup Vaillant, Michael Savage e Fabio Scotoni. Confere a assinatura dos pacotes de firmware. |
| [Oboe](https://github.com/google/oboe) | a versão do JUCE 8.0.9 | Apache-2.0 | The Android Open Source Project. Saída de áudio no Android. |
| [Jetpack Compose, AndroidX e Kotlin](https://developer.android.com/jetpack) | – | Apache-2.0 | The Android Open Source Project; JetBrains s.r.o. e colaboradores. |
| Fontes do app | Space Grotesk, Inter, JetBrains Mono | SIL Open Font License 1.1 | The Space Grotesk Project Authors; The Inter Project Authors; The JetBrains Mono Project Authors. |

<!-- creditos: fim -->

Só nos testes, fora dos instaladores: Catch2 3.9.1 (BSL-1.0).

## 4. Material não comercial: só em teste

**FMEL-1** e **SMKTRON** usam gravações de Mellotron de Bernie Kornowicz (Taijiguy), que podem ser usadas livremente,
"but cannot be used in any commercial, for profit software". Os desenhos do FMEL-1 são de Javi, com permissão dada só
àquele projeto. Por isso os dois:

- entram só com `SYNTHHUB_INCLUDE_NONCOMMERCIAL=ON` e aparecem marcados como teste;
- **nunca** vão para loja, produção, downloads públicos ou o simulador do site (`--producao` os deixa de fora).

Termos completos: `third_party/firmwares/fmel1/LICENSING.md` e `third_party/firmwares/smktron/web/CREDITOS.md`.

## 5. O que foi retirado dos firmwares

| Firmware | Fora do app | Motivo |
| --- | --- | --- |
| S1VAVE | logo, tela de abertura e identidade "Andrew GG" | direitos reservados; o `TRADEMARK.md` exige a retirada |
| SMKSYNTH | `smksynth_brand.h` (logo) e `obv_splash.h` (abertura) | sem licença de redistribuição identificada |
| FMini-1 | tela de abertura e banners da marca | idem |
| Snoop37 | ícones e Hügelton Sample Pack do Felucca | "all rights reserved", com termos ainda não publicados |

Esses arquivos continuam dentro dos submódulos, que apontam para os repositórios originais: este repositório não os
copia. O Jr-106 foi modificado (K5 como volume geral, saída sem o limitador), o que os créditos informam.
