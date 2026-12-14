# Integração da instalação em segundo plano pela LiveArea

Referência: File Manager 1.06, serviço `FMBackgroundInstaller9-Async5`, código revisado em 14/12/2026. O firmware utilizado nos testes é o Vita 3.65. Este guia descreve a implementação local atual e identifica as extensões necessárias para downloads externos e dados de jogos.

## 1. O que está disponível

| Recurso | Situação no código atual |
|---|---|
| Preparar e instalar um VPK local com serviço residente | Implementado no File Manager. |
| Copiar e extrair o VPK enquanto o usuário continua usando o aplicativo | Implementado para fontes físicas aceitas pelo fluxo `task_id=-3`. |
| Concluir a instalação após o aplicativo fechar | Implementado; a autoatualização aguarda o encerramento do próprio File Manager. |
| Autoatualizar o próprio File Manager | Implementado com encerramento do app, tarefa persistida e conferência na próxima abertura. |
| Instalar um VPK local sem Wi-Fi | O caminho local não depende de SceDownload nem de transferência HTTP. |
| Baixar uma URL no File Manager e depois oferecer instalação | Implementado pelo cliente HTTP do aplicativo. O download não sobrevive ao encerramento do processo. |
| Baixar qualquer URL e continuar após fechar o app | Ainda não é uma API pública pronta deste instalador. Requer transporte residente ou integração BGDL validada. |
| Baixar/extrair dados de jogos em segundo plano | Requer outro tipo de tarefa; o instalador atual espera VPK/SFO e promove um aplicativo. |
| Pedir download/instalação por uma API genérica do LiveAreaPlus | O controlador Vita ainda está incompleto; não tratar os comandos existentes no parser como operações disponíveis. |

**Instalação pela LiveArea, notificação de progresso e atualização oferecida pelo botão nativo da LiveArea são integrações diferentes.** Uma notificação visível não comprova que existe um download nativo SceDownload.

O VPK do File Manager inclui o módulo residente necessário à instalação local. Não é necessário instalar manualmente Download Enabler ou VitaHomebrewUpdate para esse caminho. Isso pressupõe o ambiente de homebrew/taiHEN necessário ao carregamento do módulo no SceShell; não representa suporte a um Vita sem essas permissões.

## 2. Arquitetura atual

```mermaid
sequenceDiagram
    participant A as Aplicativo produtor
    participant Q as Fila persistida no ux0
    participant S as Serviço no SceShell
    participant P as PromoterUtil
    A->>S: Verificar resposta de prontidão / carregar uma instância
    A->>Q: PREPARING + PID proprietário
    A->>A: Validar VPK, metadados, espaço e identidade
    A->>Q: Metadados, prova da origem e recibo quando for autoatualização
    A->>Q: Publicar QUEUED e sincronizar
    S->>Q: Ler tarefa publicada
    S->>S: Copiar para origem privada e extrair
    S->>Q: READY
    Note over A,S: O app pode continuar aberto durante cópia/extração
    A->>A: Encerrar quando for necessário instalar
    S->>S: Na autoatualização, aguardar encerramento do File Manager
    S->>Q: PROMOTING
    S->>P: Promover pacote preparado
    P-->>S: Resultado real
    S->>Q: DONE ou ERROR; persistir antes de limpar temporários
    A->>Q: Na próxima abertura, conferir resultado e build em execução
```

O serviço vive no **processo SceShell**, não em um thread do aplicativo cliente. Essa é a razão pela qual a cópia e a extração podem continuar após o produtor fechar. Um thread comum de um jogo ou de um file manager não oferece essa propriedade ao ser encerrado.

A revisão atual não bloqueia a instalação só porque outro aplicativo está aberto. `fm_native_self_update_wait()` espera especificamente o encerramento do File Manager quando a tarefa substitui o próprio aplicativo. Essa regra é específica do Title ID atual e precisa ser adaptada por outro projeto; ela não deve ser copiada como uma consulta genérica de todos os aplicativos.

### Componentes para consultar ou portar

| Fontes | Responsabilidade |
|---|---|
| [browser_menu.cpp](../src/browser_menu.cpp) | Produtor: `EnsureBackgroundInstaller`, operações `Op_InstallBackground`/`Op_SelfUpdate`, preparação e publicação. |
| [background_install.h](../src/core/background_install.h) | Identidade, caminhos, módulo e tag de prontidão. |
| [install_queue.h](../src/core/install_queue.h), [install_queue.c](../src/core/install_queue.c) | Registro persistido, gravação com temporário/backup, sincronização e consulta de origem em uso. |
| [local_install.h](../src/core/local_install.h), [local_install.c](../src/core/local_install.c) | Máquina de estados independente da interface gráfica. |
| [source_proof.h](../src/core/source_proof.h), [source_proof.c](../src/core/source_proof.c) | Identificação da estrutura ZIP e detecção de alteração da origem. |
| [install.c](../src/core/install.c), [vpk_assets.c](../src/core/vpk_assets.c) | SFO, preparação de metadados, normalização de assets e `head.bin`. |
| [local_queue.cpp](../modules/bginstaller/local_queue.cpp) | Consumidor residente: captura da origem, execução serializada, recuperação e limpeza. |
| [native_extract.cpp](../modules/bginstaller/native_extract.cpp), [background_zip.c](../src/core/background_zip.c) | Extração no serviço e validação do ZIP. |
| [main.c](../modules/bginstaller/main.c), [native_queue.cpp](../modules/bginstaller/native_queue.cpp) | Ciclo de vida no Shell, espera pelo contexto de instalação e promoção. |
| [native_progress.cpp](../modules/bginstaller/native_progress.cpp), [native_ui.cpp](../modules/bginstaller/native_ui.cpp) | Notificações, cancelamento e apresentação nativa. |
| [update_version.h](../src/core/update_version.h), [update_version.c](../src/core/update_version.c) | Comparação de builds e recibo de autoatualização. |
| [CMakeLists do módulo](../modules/bginstaller/CMakeLists.txt) | Fontes, bibliotecas e geração do PRX residente. |

O módulo independente é gerado como `bginstaller.suprx` e empacotado como `module/bginstaller_v9.suprx`. A variante `LP_UNIFIED` pode compilar partes do mesmo serviço dentro do LiveAreaPlus; isso não torna automaticamente disponível um controlador HTTP genérico de instalação.

## 3. Inicialização e compatibilidade

O cliente atual:

1. Serializa tentativas de inicialização no próprio processo.
2. Remove o arquivo de prontidão e espera uma resposta **nova** de um residente existente.
3. Reutiliza somente a tag compatível `FMBackgroundInstaller9-Async5`.
4. Recusa residentes anteriores conhecidos, exigindo reinício em vez de iniciar outro consumidor concorrente.
5. Se não houver resposta, encontra o SceShell (`NPXS19999`) e carrega o módulo com `taiLoadStartModuleForPid`.
6. Só aceita o encaminhamento depois da resposta de prontidão.

O servidor independente usa `fm_native_queue_init_local()`: não inicializa o transporte SceDownload para instalar um arquivo local. A checagem atual do Shell exige NID `0x5549BF1F`, correspondente ao ambiente 3.65 suportado por este código. Não remover a checagem para anunciar suporte a outro firmware sem portar e testar as interfaces envolvidas.

O VPK atual não registra automaticamente o módulo independente no boot. Após reiniciar o Vita, o aplicativo precisa carregar/verificar o residente para recuperar tarefas pendentes. Não prometer retomada antes de abrir algum cliente, nem execução durante desligamento/suspensão profunda.

## 4. Registro da fila: formato interno, não SDK estável

Caminhos atuais:

```text
ux0:data/FileManager/install-queue-v8/<token-hex-8>/
    job                 registro publicado
    job.tmp             gravação em andamento
    job.bak             proteção durante substituição
    source-proof        FmSourceProof para task_id=-3
    unpacked            tamanho descompactado; denominador opcional de progresso
    source.vpk          cópia privada, criada pelo serviço no fluxo -3
    package/            metadados preparados e conteúdo extraído
    cleaned             marcador de limpeza concluída
```

O diretório conserva `v8` no nome por compatibilidade. O **registro é versão 2**, o módulo é **v9** e sua revisão de prontidão é **Async5**. Esses números não devem ser confundidos.

`FmInstallJob` contém:

| Campo | Contrato atual |
|---|---|
| `magic` | `FM_QUEUE_MAGIC`, valor `0x34494d46`. |
| `version` | `2`. |
| `token` | `uint32_t`, único entre diretórios de tarefas; não é credencial de segurança. |
| `task_id` | `-3`: serviço captura origem física; `-2`: cópia privada já preparada; valores não negativos pertencem ao caminho BGDL separado. |
| `source_size` | Tamanho esperado do VPK. |
| `state` | Estado persistido da máquina de instalação. |
| `result` | Em `PREPARING`, PID proprietário do produtor; no resultado terminal, código da operação. |
| `titleid[12]` | Identidade validada; o leitor exige 9 caracteres A–Z/0–9 e terminador na posição 9. |
| `title[128]` | Nome UTF-8 com terminador, até 127 bytes. |
| `sfo_crc32` | CRC do SFO de origem; alteração autorizada do título é tratada na etapa de preparação. |
| `source_path[1024]` | Caminho físico validado ou caminho da cópia privada, conforme o tipo. |

Na ABI Vita atual, o registro tem 1200 bytes e `source_path` começa no offset 176. É um `struct` binário gravado pelo código, não JSON. Use o mesmo cabeçalho/ABI e as funções de leitura/gravação; não replique offsets manualmente em outro projeto. Para uma API pública, criar protocolo versionado que valide e serialize esses dados no serviço.

`fm_queue_write()` trata escritas parciais, fecha o temporário, preserva/restaura backup durante renomeações e chama `sceIoSync("ux0:", 0)`. Não substituí-la por uma única escrita direta em `job`.

### Estados e recuperação

| Estado | Valor | Significado |
|---|---:|---|
| `PREPARING` | 0 | O produtor ainda possui os arquivos parciais. |
| `QUEUED` | 1 | Publicação concluída; o residente pode consumir. |
| `INSTALLING` | 2 | Captura/extração em andamento. |
| `DONE` | 3 | A promoção retornou sucesso e o resultado foi persistido. |
| `ERROR` | 4 | Falha/cancelamento/interrupção registrados. |
| `READY` | 5 | Extração pronta, aguardando contexto seguro para promover. |
| `PROMOTING` | 6 | Promoção iniciada. |

O fluxo normal é `PREPARING → QUEUED → INSTALLING → READY → PROMOTING → DONE`.

Depois de uma interrupção, `INSTALLING` ou `PROMOTING` persistidos não são repetidos cegamente: não há prova de conclusão. O código marca erro. `PREPARING` abandonado só pode ser recuperado após confirmar a ausência do PID proprietário; idade do arquivo e app suspenso não bastam.

O retorno positivo `FM_LOCAL_FOREGROUND_UNKNOWN` de `fm_local_install_step()` não significa instalação concluída. O consumidor deve consultar o estado gravado; a impossibilidade de confirmar o estado exigido para autoatualização faz a instalação aguardar, e o worker atual limita tentativas antes de registrar erro.

## 5. Publicação de um VPK local

O algoritmo abaixo resume código existente; **não é uma função pública pronta para copiar e chamar**:

```text
verificar/reutilizar serviço compatível
reservar token e diretório exclusivo
validar Title ID esperado e caminho físico
obter tamanho do VPK + tamanho descompactado + espaço livre
capturar source-proof da origem
gravar PREPARING com o PID do produtor
preparar somente os metadados em ux0:fm-pkg
revalidar source-proof e salvar a prova
mover o estágio de metadados para a pasta package da tarefa
gravar unpacked, se disponível
se for autoatualização: gravar recibo com o build esperado
publicar QUEUED e sincronizar
só então comunicar "encaminhado" e permitir o encerramento do produtor
```

Use `BrowserMenu::QueueVpkBackground()` e seus chamadores `Op_InstallBackground`/`Op_SelfUpdate` como referência completa, incluindo limpeza em falhas e publicação de resultado incerto. Só preencher `FmInstallJob` e gravar `QUEUED` não basta: o extrator residente espera metadados e prova preparados.

Para o caminho `-3`, o espaço livre atual considera **tamanho do VPK + tamanho descompactado + 8 MiB de margem**, além da origem que já existe no armazenamento. O serviço copia a origem para `source.vpk`; durante downloads novos também é necessário contar `.part`/arquivo final, cópias temporárias e destino anterior, conforme coexistirem.

`source-proof` tem 40 bytes na ABI atual: tamanho e SHA-1 do diretório central/final do ZIP. Ele detecta alterações estruturais entre preparação e captura. **Não é o SHA-1 do arquivo inteiro, assinatura do editor nem autenticação de um download.** O payload é conferido por CRC durante a extração; para URLs externas, verificar também o hash completo anunciado por uma fonte confiável.

Não apagar, renomear ou mover a origem ou seus diretórios pais enquanto a tarefa a utiliza. O File Manager consulta `fm_queue_source_busy()` antes dessas operações; outro cliente precisa respeitar o mesmo bloqueio. O serviço não apaga o VPK original: a limpeza terminal remove sua cópia privada e estágio, depois de confirmar o resultado persistido.

### Retornos que não devem ser misturados

| Função | Convenção |
|---|---|
| `prepareVpkMetadata()` e instalação de VPK | Em geral `1` sucesso, `0` cancelamento, negativo erro; conferir a função chamada. |
| `fm_queue_write()` | `0`/não negativo indica gravação/sincronização aceita; negativo é erro. |
| `downloadUrlEx()` | **`0` sucesso, `1` cancelamento**, negativo erro. |
| `lp_transfer_run()` | Retorna `LpResult`; sucesso é `LP_OK`. |

Não use um único `if (resultado > 0)` para toda a cadeia de download e instalação.

## 6. Autoatualização de outro aplicativo

Para portar o comportamento, o outro app precisa:

1. Ler a identidade do VPK e exigir o próprio Title ID para o botão de autoatualização.
2. Exibir versão/build atual e pacote; pedir a confirmação correspondente para atualização, reinstalação ou downgrade.
3. Publicar a tarefa e seu recibo antes de sair.
4. Encerrar o processo. Apertar PS e deixá-lo suspenso não equivale a encerrar.
5. Deixar o residente esperar o contexto de promoção e liberar o registro do app-alvo quando necessário.
6. Na próxima abertura, comparar o build em execução com o esperado e consultar o resultado da tarefa.

O encerramento do aplicativo é esperado. Ele não deve substituir o próprio `eboot.bin` enquanto executa, nem tentar continuar mostrando uma tela de sucesso depois de sua promoção.

O File Manager embute `resource/build-info.txt`:

```ini
format=1
version=01.06
build=20261212022443
fingerprint=4a0a18a9fc51f97eed1a91b9e7aea0d80bdc72d6
```

Esse é um exemplo real de build, não um valor a reutilizar. [write_build_info.py](../tools/write_build_info.py) calcula a fingerprint dos inputs empacotados e usa o horário UTC dos inputs para ordenar builds. A comparação atual considera versão numérica, fingerprint igual e, se necessário, build. Fingerprints diferentes com o mesmo horário não têm ordem conhecida. O nome do arquivo VPK não determina a versão.

O recibo atual é `ux0:data/FileManager/self-update.pending`, com token e `FmBuildInfo` esperado; ao concluir a conferência, passa para `self-update.last`. `DONE` sem build esperado em execução deve ser informado como **não confirmado**. `QUEUED`/`READY`/`PROMOTING` são pendência, não sucesso.

Para oferecer atualização pelo botão nativo da LiveArea, a comparação do feed também pode exigir `APP_VER` maior. Reconhecer builds internos diferentes com `APP_VER` igual no aplicativo não garante que o botão nativo oferecerá essa atualização.

### Pontos obrigatórios de adaptação

O código atual ainda é específico do File Manager. Antes de reutilizá-lo, revisar:

- `FILEMGR01`, `FM_BG_APP_TITLEID` e a proteção de autoatualização no instalador direto.
- Caminho de `FM_BG_MODULE`, diretório de dados, estágio `ux0:fm-pkg` e recibos.
- Mensagens/ícone de fallback de `local_queue.cpp`, que ainda citam o File Manager.
- Nomes/compatibilidade dos módulos e a garantia de **um único consumidor residente**.
- Retomada no lançamento, confirmação de identidade e serialização dos produtores.

Não iniciar um instalador residente independente por aplicativo sem coordená-los: mutexes locais a cada módulo não serializam dois serviços distintos, e os hooks/notificações compartilhados podem conflitar. Também não fazer dois produtores prepararem `ux0:fm-pkg` simultaneamente.

A opção preferida para vários projetos é um serviço único com API de cliente e estágio exclusivo por tarefa. Essa extração para um SDK/broker multiapp é trabalho adicional; não é correto anunciar o `bginstaller_v9.suprx` atual como um SDK genérico já pronto.

## 7. URL externa → VPK → instalação

### Fluxo utilizável hoje, com download no app aberto

```text
URL HTTPS → cliente HTTP do aplicativo → arquivo .part
→ validar tamanho/hash/identidade → publicar arquivo local completo
→ preparar/publicar tarefa local → fechar o app se for autoatualização
→ serviço residente extrai e instala
```

As referências são [download.h](../src/core/download.h), [download.c](../src/core/download.c) e o fluxo de QR Code em `browser_menu.cpp`.

O cliente usa libcurl, CA em `app0:resource/cacert.pem`, valida certificado/hostname e segue redirecionamentos limitados. Uma URL HTTPS não pode redirecionar para HTTP. O download atual usa arquivo de saída truncado, remove saída em falha/cancelamento e **não fornece retomada persistente automática**. A extensão sozinha não comprova que a resposta é VPK: uma página HTML de erro precisa ser rejeitada antes de instalar.

Ao mover o transporte para o SceShell, não reutilizar esse caminho `app0:` como se ainda apontasse para o aplicativo produtor. Usar certificados e outros recursos em endereço físico estável do serviço, ou incorporados ao módulo. Pelo mesmo motivo, o produtor não pode encaminhar `app0:arquivo.vpk` ao residente: a origem precisa continuar acessível fora do processo e durante a substituição do próprio app.

Esse caminho resolve a instalação após baixar; **não faz o download continuar quando o produtor fecha**. Uma pasta Downloads ou uma notificação não altera essa propriedade.

### O que é necessário para download realmente residente

Escolher e implementar uma destas alternativas no serviço compartilhado:

| Transporte | Trabalho necessário |
|---|---|
| SceDownload/BGDL nativo | Registrar tarefa real, associar identidade ao pacote, validar HTTPS/redirecionamentos/erros e conectar a conclusão ao estágio de instalação. |
| Worker HTTP/TLS residente | Manter rede, certificados, `.part`, retomada, integridade, cancelamento, persistência e notificações no SceShell. |

`fm_bgdl_register()` e o caminho BGDL ainda existem nas fontes. A implementação local atual usa IDs negativos e não chama esse transporte para VPKs locais. O histórico de servir uma cópia local por HTTP ao SceDownload foi substituído nesse caso; não reintroduzi-lo para arquivos que já estão no Vita, pois adiciona cópia/transferência e dependência de rede desnecessárias.

A porta `47870` corresponde à ponte loopback da implementação BGDL quando inicializada; **não é uma API pública para enviar qualquer URL**. A porta LiveAreaPlus `47871` tem parser de comandos, porém o controlador Vita consultado responde `503 error=update_controller_not_ready` para operações de update ainda não implementadas. Ter um enum `DOWNLOAD`/`INSTALL` no cabeçalho não comprova que existe um downloader operacional.

Há componentes reaproveitáveis em [transfer.h](../third_party/liveareaplus/include/liveareaplus/transfer.h), [transfer.c](../third_party/liveareaplus/src/transfer.c), [job.h](../third_party/liveareaplus/include/liveareaplus/job.h) e [job.c](../third_party/liveareaplus/src/job.c):

- `lp_transfer_run()` usa callbacks de I/O fornecidos pelo integrador; não abre sozinho uma conexão Vita.
- Valida resultado HTTPS/TLS, tamanho anunciado, URL final e no máximo cinco redirecionamentos no seu contrato.
- Na retomada, exige resposta parcial coerente; se o servidor ignorar Range e retornar 200, reinicia sem anexar dados duplicados.
- Recalcula hash do prefixo retomado, confere SHA-1 completo do release e exige `finalize_staged` para sincronizar/verificar a extensão final.
- Os tipos atuais descrevem releases de aplicativos; não são ainda um contrato genérico de dados de jogos.

Para um protocolo novo, prever hash completo SHA-256 e metadados confiáveis/assinados. SHA-1 já aparece por compatibilidade com os feeds atuais; não confundi-lo com uma garantia de autenticidade. Não desativar TLS para contornar erros de conexão.

## 8. Downloads de dados de jogos

Um ZIP de dados não deve ser disfarçado de VPK. O extrator atual pula metadados previamente preparados e espera SFO/head; a etapa final chama PromoterUtil. Esses passos são específicos da instalação de aplicativos.

Para dados, criar outro tipo de tarefa com este fluxo **a implementar**:

```mermaid
flowchart LR
    A[Manifesto do jogo] --> B[Download residente para .part]
    B --> C[Tamanho e hash completo]
    C --> D[Extração em estágio exclusivo]
    D --> E[Validar arquivos e espaço]
    E --> F[Aguardar jogo fechar se os dados estiverem em uso]
    F --> G[Ativar nova versão dos dados]
    G --> H[Persistir recibo e notificar conclusão]
```

Contrato proposto, **não aceito pela fila binária atual**:

```json
{
  "schema_version": 1,
  "kind": "game_data",
  "owner_title_id": "GAME00001",
  "url": "https://example.com/game/data-v2.zip",
  "expected_size": 123456789,
  "hash_algorithm": "sha256",
  "expected_hash": "<64 caracteres hexadecimais reais>",
  "destination_id": "game-assets",
  "data_version": "2",
  "archive": "zip"
}
```

O `destination_id` deve ser resolvido pelo serviço para uma raiz autorizada do proprietário, por exemplo `ux0:data/GAME00001/assets`. Não aceitar um caminho arbitrário vindo da URL/arquivo compactado. Distinguir proprietário, app-alvo e destino dos dados.

A implementação precisa persistir tamanho baixado, identificação estável do conteúdo (ETag/Last-Modified quando utilizados), hash, tamanho descompactado, versão e estado. Dados devem ser escritos em diretório temporário; só ativar após validar tudo. Manter a versão anterior até a troca concluir. Não presumir uma transação atômica de múltiplos arquivos no FAT: usar diretórios versionados e ponteiro/recibo de versão, ou journal com recuperação.

Rejeitar caminhos absolutos, `..`, aliases por caixa, colisões e entradas especiais não suportadas. Limitar contagem de arquivos, profundidade, bytes extraídos e expansão. Não sobrescrever os dados de um jogo em execução. Cancelar deve remover somente temporários pertencentes à tarefa e preservar a versão ativa.

Nesse tipo de tarefa **não chamar PromoterUtil**, não gerar `head.bin`, não criar bolha e não renomear um ZIP para `.vpk`. A notificação representa um download/extração de dados, não uma instalação de aplicativo.

## 9. Perfil por aplicativo e API compartilhada

Cada app pode embutir `sce_sys/liveareaplus.ini`, conforme os parsers do LiveAreaPlus. Exemplo de configuração, com URLs ilustrativas:

```ini
[LiveAreaPlus]
schema_version=1
title_id=GAME00001

[Search]
url=https://example.com/game

[Updates]
manifest_url=https://example.com/game/GAME00001-ver.xml

[LiveArea]
hide_store=1
```

O Title ID deve corresponder ao SFO. O perfil indica recursos/URLs; não concede acesso irrestrito a arquivos, não implementa transporte e não transforma `hide_store` em capacidade garantida do firmware. O projeto não precisa usar um repositório único do WolffsRoom: o perfil deve apontar para o manifesto do próprio app.

Para transformar o código em integração multiapp, a API futura deve oferecer: consulta de capacidades/versão; submissão de VPK local; submissão de download VPK; submissão de dados; consulta/cancelamento por token e proprietário; recibo de conclusão. Validar capacidade real antes de oferecer a opção na UI. **Essas operações genéricas não foram criadas por esta documentação.**

Não confiar em Title ID digitado no pedido como autenticação. Os arquivos atuais em armazenamento compartilhado e tokens da fila não isolam produtores hostis. O serviço compartilhado precisará vincular origem/identidade/permissões e validar todos os pedidos. URLs com tokens temporários/autenticação também exigem uma política de renovação e de registro em logs.

## 10. Validação antes de integrar em outro projeto

| Cenário | Resultado esperado |
|---|---|
| VPK local, Wi-Fi desligado | Cópia/extração/promoção continuam sem registrar download de rede. |
| App produtor continua aberto | Pode preparar; promoção aguarda a saída do primeiro plano. |
| PS apenas suspende o app | Não considerar isso encerramento nem confirmar a atualização. |
| Atualizar, reinstalar, pacote anterior | A relação de versão/build é correta; downgrade/reinstalação têm confirmação própria. |
| Pacote com outro Title ID no auto-update | Rejeitado antes da publicação. |
| Arquivo original alterado/movido após enfileirar | Alteração recusada/detectada; não instalar conteúdo diferente do aprovado. |
| Falta de espaço, escrita curta, CRC inválido | Resultado persistido de erro; nenhuma promoção parcial aprovada. |
| Queda em PREPARING/INSTALLING/PROMOTING | Respeitar proprietário e regras de recuperação; não repetir promoção sem prova. |
| Dois clientes/instalações simultâneos | Um único serviço/estágio proprietário; sem colisão nem notificações duplicadas. |
| Encerrar o produtor após QUEUED | Serviço continua; origem privada/dados da tarefa permanecem válidos. |
| Reiniciar o Vita | Recuperação conforme o mecanismo de carregamento; não prometer boot automático inexistente. |
| URL GitHub com redirects, 404 ou HTML | Validar transporte e payload; falha nunca vira VPK publicado. |
| Retomada com HTTP 200, 206 incorreto ou conteúdo alterado | Reiniciar/rejeitar conforme contrato; não concatenar arquivos diferentes. |
| Dados de jogo | Sem promoção de app; destino restrito, versão antiga preservada e ativação recuperável. |

Testes existentes de referência: [local_install.ps1](../tests/local_install.ps1), [local_preparation.ps1](../tests/local_preparation.ps1), [resident_snapshot.ps1](../tests/resident_snapshot.ps1), [background_zip.ps1](../tests/background_zip.ps1), [background_service_startup.ps1](../tests/background_service_startup.ps1), [native_progress.ps1](../tests/native_progress.ps1), [resident_startup.ps1](../tests/resident_startup.ps1), [resident_stop.ps1](../tests/resident_stop.ps1) e a suíte de transferência no projeto LiveAreaPlus.

Testes com mocks e compilação ARM não substituem validar no Vita: fechar o app, desligar Wi-Fi no caso local, acompanhar progresso/notificação, instalar a atualização e conferir o executável/build realmente em uso.

## 11. Créditos e documentação histórica

Preservar os créditos/licenças dos arquivos reutilizados, incluindo File Manager, VitaShell/FMVita, BetterHomebrewBrowser, taiHEN e bibliotecas utilizadas. Este repositório inclui [GPL-3.0](../LICENSE); os módulos identificam suas origens nos cabeçalhos. O fluxo envolve mais fontes e dependências do que um único arquivo `.suprx`.

[v1.0-livearea-installation.md](v1.0-livearea-installation.md) registra as versões antigas v5/HTTP/BGDL. Não usar esse histórico como descrição do caminho local Async5. [native-livearea-updates.md](native-livearea-updates.md) trata da integração do botão nativo/feed e também contém histórico de testes; não equivale ao instalador local descrito aqui.
