# Instalação configurável na LiveArea e diagnóstico

Em Ajustes, **Instalar VPK na LiveArea** oferece:
- Apenas a partir de 100 MB (padrão, limiar de 100 MiB).
- Qualquer VPK.
- Desativado: VPKs comuns usam o instalador em primeiro plano.

A autoatualização do File Manager sempre usa o serviço da LiveArea, mesmo com a opção desativada. O aplicativo fecha após publicar a tarefa para permitir substituir seu próprio executável. A preferência é salva como `vpk_livearea=0/1/2` no config.txt do File Manager; configurações anteriores mantêm o padrão.

A escolha vale para a confirmação individual, o fluxo de VPK baixado/QR e Inst. Todos. Os pacotes continuam sendo confirmados pelo usuário. Não há confirmação adicional de método depois de escolhida a política. Em lotes mistos, pacotes elegíveis são preparados e persistidos sob propriedade do produtor; somente após terminar a preparação/instalação dos outros itens são publicados para o serviço. Cancelamento descarta os preparativos não publicados. Erro de publicação preserva os dados quando não é possível garantir que a tarefa não tenha sido recebida. O resumo distingue instalados de enviados à LiveArea. Lote com atualização do próprio File Manager fecha o aplicativo depois de publicar as tarefas.

A área temporária de preparação é compartilhada. Por isso, um novo pedido é impedido até a conclusão das tarefas ativas antes de reutilizá-la; para enviar vários VPKs em uma operação, usar Inst. Todos. Esta alteração não transforma a preparação inicial em um download remoto nem termina a integração do atualizador nativo do LiveAreaPlus.

Em Ajustes, **Diagnóstico de instalação** permite:
- Verificar módulo: utiliza a mesma rotina serializada da instalação, solicita uma resposta nova e compatível do serviço e só carrega o helper se necessário. Não instala nenhum VPK. Arquivo presente e serviço respondendo são estados distintos.
- Ver fila: lê no máximo 256 entradas, conta estados válidos e informa erros ou truncamento; não reenvia nem apaga tarefas.
- LiveAreaPlus: consulta somente o endpoint local de estado, com prazo de dois segundos. Não migra plugins nem inicia os diagnósticos antigos. Capacidade configurada não é declarada validada.

Os testes rodam na fila de trabalho, com indicação de Aguarde e a página desativada até a conclusão. O resultado aparece em uma modal e é anexado a `ux0:data/FileManager/install-diagnostic.log`. O serviço também mantém os registros existentes em `bginstall.log`. Ausência de resposta do LiveAreaPlus não significa que o instalador local esteja indisponível.

Validação: testes reais de roteamento (limiar, políticas, identidade e autoatualização), preparação (prova de origem, cancelamento e falhas), publicação de lotes e máquina de estados do consumidor. Compilação ARM e verificação do pacote são executadas antes da entrega. O teste desta interface no Vita ainda deve ser feito pelo usuário.

Nenhuma tag/release pública ou alteração dos plugins/tai faz parte deste VPK.
