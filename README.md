# MixAura AudioLab — Auto-Tune 007 (VST3 nativo, Windows x64)

## Revisao de teste FL Studio
- Auto-Key inicia em Detect + Apply por padrao.
- Teste Vocal (carregamento de arquivo, Play, Loop e A/B) removido da interface.
- Seletor Quality removido da interface; modo interno de baixa latencia permanece como padrao.
- PSOLA usa fallback seco alinhado quando nao ha janela de grao cobrindo a amostra, evitando zeros artificiais.


## Situação real desta entrega

O workflow `.github/workflows/build-windows.yml` executa build Release x64 no Windows ao receber push na branch `main` ou por acionamento manual no GitHub Actions. O ZIP VST3 só será considerado entregue após o workflow concluir e o artefato ser publicado.
| Item | Situação |
|---|---|
| Motor DSP (C++17) | Compilado (Linux, Clang/Zig -O2) e **testado: 19/19 testes passaram** (saída completa em `tests/RESULTADOS-engine_tests.txt`) |
| `PluginProcessor.cpp` / `PluginEditor.cpp` (com presets e Teste Vocal) | Compilados como objeto contra **JUCE 8.0.4** (Linux) **sem erros** |
| CMake | Configuração testada no Linux até os módulos JUCE; parou por falta de `pkg-config` (dependência só do Linux, não se aplica ao Windows) |
| Teste Vocal / A/B / troca de presets na interface | Código compilado, **não executado** (precisa do plugin rodando no Windows) |
| VST3 Windows x64 | **NÃO gerado** — o ambiente não tem MSVC/Windows SDK. Compile no Windows (abaixo) |
| pluginval / FL Studio | **Não executados** (dependem do binário Windows) |
| Comparação A/B com Waves/Antares, vozes reais | **Não realizada** |

## Compilar no Windows x64 (Visual Studio 2022 + CMake ≥ 3.22)
```
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\Release\engine_tests.exe
```
O CMake baixa o JUCE 8.0.4 sozinho (ou use `-DJUCE_DIR=C:\JUCE`).
VST3 gerado em: `build\MixAuraAutoTune007_artefacts\Release\VST3\Auto-Tune 007.vst3`

Validar: `pluginval.exe --strictness-level 10 --validate "Auto-Tune 007.vst3"`

**Instalar no FL Studio:** copie a pasta `Auto-Tune 007.vst3` para `C:\Program Files\Common Files\VST3\`. Depois, no FL Studio, vá em *Options → Manage plugins → Find plugins* e insira o plugin no Mixer, na faixa da voz.

## Estrutura
- `engine/` — motor DSP puro: `PitchDetector.h` (YIN), `PsolaShifter.h` (TD-PSOLA), `KeyDetector.h` (Auto-Key), `Scales.h` (12 notas, 13 escalas), `TuneEngine.*`.
- `plugin/` — processador JUCE (parâmetros, automação, estado, latência, bypass, presets) e interface.
- `tests/EngineTests.cpp` — testes objetivos com voz sintética (pulso glotal + 3 formantes de vogal /a/).

## Correções da v2
- **Bug real corrigido no detector**: a guarda de oitava podia travar na sub-oitava após uma troca de nota, e a saída caía 12 semitons em notas como G3 (encontrado pelo novo teste de presets: 22 quadros). A guarda agora é assimétrica, e o teste deu 0 quadros em todos os 16 presets.
- **ZIP v1**: extraído em pasta limpa, estava íntegro, mas vinha sem presets, sem Teste Vocal e com o bug acima. O link de download vinha de um app não publicado e só funciona dentro do editor. A v2 foi reconstruída e verificada extraindo e compilando os testes **a partir do próprio ZIP**.

## Resultados medidos (engine_tests, 48 kHz, sandbox Linux x64)
| Teste | Resultado |
|---|---|
| Detecção F0 E2–A5: pior erro | 0.34 cents |
| Erros de oitava | 0 frames |
| Correção Natural A3 +35c / E2 −40c | 0.41 / 0.53 cents de erro residual |
| Hard Tune A5 +45c | 0.44 cents |
| Vibrato: centro / profundidade | 0.42 cents / 85 cents p‑p preservados (entrada 80) |
| 12 notas isoladas como destino | 12/12 |
| 13 escalas × 3 tons | 39/39 saídas dentro da escala |
| Nota E desativada | evitada (→ 65.0) |
| Auto-Key (melodia em Sol maior, 25 s, com pausas) | Sol maior, 0 trocas após confirmação |
| Slide G3→C4 | 0 saltos > 1.5 semitom |
| Cliques em trocas de nota (Hard Tune) | maior degrau 0.98× o da entrada |
| Sessão 60 s com Auto-Key aplicado | sem NaN/estouro |
| Silêncio + ruído | pico 0.089 (sem explosão) |
| 16 presets (melodia C2–E5 desafinada +30c, vibrato, melisma de 90 ms) | 16/16 sem NaN, sem clique (degrau ≤ 1.0× a entrada), sem estouro, sem erro de oitava; erro residual de 4.7 c (Auto-Tune Trap Pesado) a 15.1 c (Auto-Tune Natural, que corrige menos de propósito) |
| **Latência** Baixa Latência / Alta Qualidade | **1204 amostras = 25.1 ms** / **1924 = 40.1 ms** |
| **CPU estéreo** (1 núcleo do sandbox) | **6.9 %** / **25.8 %** |

Os valores de CPU dependem da máquina; meça no seu PC com `engine_tests`.

## Relatório técnico
1. **Arquitetura**: análise mono, YIN por hop, fila de alinhamento (sincroniza a decisão com o grão sintetizado), decisão musical, suavização por amostra, TD‑PSOLA por canal (mesmo período/razão = estéreo coerente) e crossfade com o sinal seco atrasado (bypass sem clique, sempre alinhado).
2. **F0**: YIN/CMND, primeiro mínimo abaixo do limiar, guarda de oitava temporal, interpolação parabólica, gate de energia e hangover. Alta Qualidade adiciona mediana de 3 e faixa até 50 Hz.
3. **Sibilantes, respirações e silêncios**: quadros sem F0 confiável (YIN acima do limiar ou energia < −52 dBFS) voltam à razão 1.0 em 20 ms e o PSOLA reconstrói o sinal sem alteração (identidade Hann 50%). Nada é cortado ou sintetizado.
4. **Auto-Key**: histograma de notas sustentadas (≥ 80 ms) × confiança, memória de 30 s, perfis Krumhansl‑Kessler (24 tons). Confirma com ≥ 3 s de evidência, r ≥ 0.55, margem ≥ 0.03 e 3 avaliações iguais. Só troca com vantagem ≥ 0.08 sustentada por 3 s. Modos Off / Detect / Detect + Apply, mais o botão "Usar tonalidade detectada".
5. **Formantes**: o TD‑PSOLA preserva o envelope (cada grão mantém a resposta do trato vocal). Ideal até ±2–3 semitons; acima de 5 semitons a qualidade cai (limitação do método).
6. **Alinhamento de ciclos**: as marcas avançam exatamente um período detectado. Também testei alinhar ao pico glotal (±T/4), e o resultado medido foi **pior** (A5: 4.75 cents de erro; 11/12 notas), então revertí.
7. **Latência reduzida**: a marca de análise passou a ser a última ≤ marca de síntese, o que baixa o requisito de 2.5T para 2T. Baixa Latência caiu de 31.3 ms para **25.1 ms** e Alta Qualidade de 50 ms para **40.1 ms**. CPU HQ caiu de 35.7% para 25.8% (hop 4 ms). Ainda **não é latência zero**.
8. **Tempo real**: alocação só em `prepareToPlay`, troca de qualidade sem alocação, `ScopedNoDenormals`, proteção NaN/Inf, sem locks, I/O ou rede no callback, telemetria por atômicos.
9. **Parâmetros (automatizáveis, salvos no projeto)**: Key, Scale (13), Mode (Natural/Hard Tune), Auto-Key, Retune Speed (0–400 ms), Amount, Flex Tune, Humanize, Natural Vibrato (0–200% do original), Tracking (limiar YIN 0.06→0.22), Bypass (mapeado ao bypass do host) e as 12 notas. Quality não é automatizável (muda a latência).
10. **Presets (20, em `engine/Presets.h`)**: são programas do host e ficam no menu da interface, agrupados em Correção, Efeito e Estilos. Ao carregar um preset, os parâmetros reais mudam, e depois cada controle pode ser editado à mão. A preservação de formantes é do próprio motor (TD-PSOLA) e vale para todos os presets. A suavidade das transições vem de Retune, Humanize e Flex.
    - Os presets de "Estilos" (Auto-Tune Matuê, Teto, WIU e Will) são **referências de sonoridade**. **Não** são configurações oficiais nem exatas desses artistas.
    - Valores e lógica: veja os comentários em `engine/Presets.h`. Resumo: Retune de 0–3 ms dá efeito eletrônico (Matuê, Auto-Tune Trap Pesado, Hyper); 5–10 ms dá correção firme (funk e trap melódico); 15–35 ms é musical (Equilibrado, Vocal Profissional); 45–60 ms é natural.
11. **Teste Vocal (dentro do plugin, `plugin/TestPlayer.h`)**:
    - Carrega WAV, MP3, AIFF, FLAC ou OGG (até 10 min). O arquivo substitui a entrada da faixa e passa pelo **motor real**.
    - Controles: Play/Stop, voltar ao início, Loop, e **A/B** (A = original, B = corrigido, com o mesmo atraso e troca suave de 20 ms). Os presets podem ser trocados durante a audição.
    - Sem arquivo, o plugin processa a voz da faixa do FL Studio, e o A/B funciona do mesmo jeito.
    - Seguro em tempo real: o arquivo é decodificado fora da thread de áudio, a troca usa tryLock e a memória é liberada fora da thread de áudio.
12. **Interface**: marca MixAura AudioLab / Auto-Tune 007, presets, mostrador com nota corrigida, nota detectada e desvio em cents, gráfico entrada × corrigida, medidores In/Out, 12 notas (destacando as ativas), status do Auto-Key e configurações avançadas (Quality, Tracking).
13. **Licenciamento**: não implementado (integração futura com o MixAura Admin).

## Pendências reais
- Compilar o VST3 no Windows, rodar `engine_tests` e `pluginval`, e testar no FL Studio (carregar, automação, salvar/reabrir projeto, buffers de 64 a 2048).
- Testes com vozes reais e A/B com Waves Tune/Antares.
- Latência de 25 ms: para monitoramento abaixo de 10 ms será preciso um modo com grãos assimétricos ou previsão de período.
- Deslocamentos > 5 semitons perdem qualidade (PSOLA).
- "Auto-Tune" é marca registrada da Antares: avalie o nome comercial antes de distribuir.


## Presets (16, nomes em portugues)
Correcao: Auto-Tune Natural, Voz Natural, Suave, Equilibrado, Vocal Profissional, Forte, Rapido.
Efeito: Auto-Tune Melodico, Pesado, Trap Pesado (Hard Tune), Funk, Funk Melodico.
Estilos (referencias de sonoridade, NAO configuracoes oficiais dos artistas): Auto-Tune Matue, Teto, WIU, Will.
Cada preset define Retune Speed, Amount, Flex Tune, Humanize, Natural Vibrato, Tracking e Modo (ver engine/Presets.h).

## Status de validacao (honesto)
- EXECUTADO: testes do motor (tests/EngineTests.cpp) - todos passaram, ver tests/RESULTADOS-engine_tests.txt.
- EXECUTADO: PluginProcessor.cpp e PluginEditor.cpp compilados como objeto contra JUCE 8.0.4 (Linux, sem erros).
- NAO EXECUTADO: build do VST3 Windows x64 (sem MSVC/Windows SDK neste ambiente), teste dentro do FL Studio.
Para gerar o VST3: Windows + Visual Studio 2022 + CMake:
  cmake -B build -G "Visual Studio 17 2022" -A x64
  cmake --build build --config Release
O plugin fica em build/AutoTune007_artefacts/Release/VST3/.
