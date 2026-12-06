# StockManager

StockManager 0.1.0 é uma ferramenta local de controle de estoque para manter um catálogo, registrar alterações de saldo e consultar inventário e valores. Ela reúne informações que normalmente ficariam espalhadas entre planilhas e anotações.

O projeto usa C17, CMake e CTest. No Windows x64, a interface gráfica usa a API Win32 e os controles comuns do sistema. No Linux, o mesmo núcleo pode ser compilado com a interface de terminal.

![Captura real do dashboard do StockManager no Windows, com quatro produtos fictícios](docs/stockmanager-dashboard.png)

## Funcionalidades

- Cadastro, consulta, edição, listagem e desativação de produtos. Pesquisa por ID, SKU, nome ou categoria e ordenação por nome, quantidade, preço de venda ou categoria.
- Entrada, saída e ajuste de inventário. O histórico registra quantidade, saldos anterior e posterior, data, horário e observação. Os filtros de produto, tipo e período podem ser combinados.
- Painel com produtos ativos, unidades, estoque baixo, itens zerados, custo total e valor potencial de venda.
- Relatórios de inventário completo, estoque baixo, itens zerados, categoria, valor financeiro e histórico. Todos podem ser exportados em CSV.
- Armazenamento binário local com verificação de integridade e backup restaurável.

## Uso

Extraia o ZIP e abra `StockManager.exe` com um duplo clique. A janela abre diretamente no dashboard. Use a barra lateral para navegar entre **Dashboard**, **Produtos**, **Movimentações**, **Relatórios** e **Backups**.

1. Em **Produtos → Novo produto**, crie o SKU `PAP-001` com nome `Caderno A5`, categoria `Papelaria`, custo `8,40`, venda `16,90`, saldo `24` e mínimo `5`. Você pode selecionar uma linha para consultar ou editar seus detalhes.
2. Em **Movimentações → Nova saída**, informe o ID do produto e a quantidade `3`. Confira o saldo atualizado. Em **Ajustar saldo**, informe o saldo contado e confirme. Dê um duplo clique em uma linha para consultar a movimentação.
3. Em **Relatórios**, selecione **Valor financeiro** e clique em **Exportar CSV**. Importe o arquivo em uma planilha usando UTF-8, ponto e vírgula e vírgula decimal.
4. Em **Backups**, clique em **Criar backup**. Use **Restaurar backup** para recuperar os dados da cópia.

O saldo inicial positivo gera uma entrada no histórico. Após a desativação, o produto continua disponível para consulta e seu histórico fica associado ao mesmo ID. O painel e o relatório financeiro consideram produtos ativos. Estoque baixo inclui o saldo igual ao mínimo e pode incluir produtos zerados.

### Diretório de dados

| Sistema | Diretório padrão |
| --- | --- |
| Windows | `%LOCALAPPDATA%\StockManager` |
| Linux | `$XDG_DATA_HOME/StockManager`, ou `~/.local/share/StockManager` |

A opção `--dados` permite usar um diretório separado. Na interface de terminal, defina `NO_COLOR=1` para desativar cores ANSI. Em terminais estreitos, os produtos aparecem em blocos de detalhes.

```powershell
.\StockManager.exe --dados "$env:TEMP\StockManager-teste"
.\StockManager.exe --versao
```

### Backup e recuperação

O menu guarda uma cópia em `backup.bin`. A criação de uma nova cópia substitui a anterior após confirmação. Para guardar várias gerações, copie o arquivo para outro local. A restauração normal valida o backup antes de substituir o estado atual e mantém os próximos IDs acima dos já atribuídos nesse estado.

Se `stock.bin` estiver corrompido, a aplicação interrompe a abertura e preserva o arquivo. Para recuperar uma cópia, feche a aplicação, copie `backup.bin` para um diretório novo com o nome `stock.bin` e abra-o com `--dados`. A aplicação valida o arquivo antes de carregá-lo. Essa recuperação isolada recupera os registros e os contadores da cópia escolhida.

## Compilação

No Windows, use CMake 3.16 ou superior, Ninja e o GCC x64 com `windres` do ambiente UCRT64 do MSYS2, com as ferramentas no `PATH`. O ícone original e o manifesto são incorporados durante a compilação. O projeto permite compilar em caminhos com acentos.

```powershell
cmake -S . -B build/windows-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/windows-x64 --parallel
ctest --test-dir build/windows-x64 --output-on-failure
.\build\windows-x64\StockManager.exe
```

No Linux, use GCC ou Clang e CMake. A compilação e a execução em Linux ainda aguardam validação.

```sh
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux --parallel
ctest --test-dir build/linux --output-on-failure
./build/linux/StockManager
```

### Distribuição Windows x64

```powershell
.\scripts\package-windows.ps1
```

O script configura a compilação Release, roda o CTest, verifica a arquitetura do executável e cria o ZIP e seu SHA-256 em `dist/`. Também aceita caminhos explícitos pelos parâmetros `-CMake`, `-CTest`, `-Ninja` e `-Compiler`. O pacote contém o executável, a licença MIT, as instruções de uso e os avisos do runtime incorporado pelo GCC/MinGW-w64. A ordem e as datas das entradas do ZIP são fixas. Para reproduzir o mesmo arquivo, use o mesmo código, toolchain e versão do PowerShell/.NET.

```powershell
Get-FileHash .\dist\StockManager-0.1.0-windows-x64.zip -Algorithm SHA256
```

## Arquitetura

| Módulo em `src/` | Responsabilidade |
| --- | --- |
| `desktop.c` | Janela Win32, navegação e dashboard |
| `desktop_views.c`, `desktop_forms.c` e `desktop_actions.c` | Tabelas, formulários e ações da interface gráfica |
| `main.c` e `interface.c` | Inicialização e menus de terminal no Linux |
| `products.c` | Catálogo, IDs, busca, ordenação e exclusão lógica |
| `movements.c` | Entradas, saídas, ajustes e filtros do histórico |
| `reports.c` | Indicadores, seleção de registros e exportação CSV |
| `storage.c` | Serialização, validação e publicação de snapshots |
| `backups.c` | Cópia local e restauração |
| `input.c` | Leitura limitada, validação UTF-8, datas e valores |
| `platform.c` | Caminhos, console, bloqueio e operações de arquivo por sistema |

As entidades ficam em vetores alocados dinamicamente. O catálogo é mantido em ordem de ID para buscas binárias. A listagem ordena referências aos produtos sem alterar essa ordem. Os valores monetários são centavos inteiros, com totais calculados em 64 bits. Os CSVs têm BOM UTF-8, CRLF, aspas escapadas e tratamento de campos textuais que possam ser interpretados como fórmulas.

### Formato binário

`stock.bin` e `backup.bin` usam o mesmo formato versão 1. O cabeçalho contém a assinatura ASCII `STOCKMGR`, a versão, as duas contagens e os próximos IDs. Os registros de produto vêm antes das movimentações. Inteiros usam 32 bits em ordem little-endian. Os campos de texto têm largura fixa, UTF-8 e terminação NUL. O último inteiro é um CRC-32 dos bytes anteriores.

Durante a leitura, a aplicação verifica tamanho, CRC, campos, SKUs, ordem dos IDs, referências e toda a sequência de saldos. Na gravação, um arquivo temporário no mesmo diretório recebe o snapshot completo. A aplicação sincroniza e fecha esse arquivo antes de substituir o anterior com uma operação do sistema de arquivos. A sessão mantém um bloqueio exclusivo no diretório. No Linux, a aplicação tenta sincronizar também o diretório após a publicação.

## Testes

O CTest executa uma suíte em C com dados temporários. Ela cobre cadastro, SKU duplicado, pesquisa, edição, desativação, movimentações, limites, reabertura, corrupção, coerência entre saldo e histórico, falha de gravação, filtros, CSV e restauração. A janela gráfica foi exercitada no Windows x64 com uma base fictícia.

Com uma toolchain que forneça AddressSanitizer e UndefinedBehaviorSanitizer, execute:

```sh
cmake -S . -B build/sanitize -DCMAKE_BUILD_TYPE=Debug -DSTOCK_SANITIZE=ON
cmake --build build/sanitize --parallel
ctest --test-dir build/sanitize --output-on-failure
```

Use `-DSTOCK_SANITIZERS=undefined` se estiver disponível apenas o UndefinedBehaviorSanitizer.

## Limitações

- A ferramenta atende uma sessão local por diretório. Use um sistema de arquivos local que ofereça bloqueio e substituição atômica.
- Limites por base de 10.000 produtos e 1.000.000 de movimentações. Cada gravação reescreve o snapshot completo e pode ficar mais lenta com históricos extensos.
- A busca ignora diferenças de maiúsculas e minúsculas em ASCII. Caracteres acentuados são comparados pela sua representação UTF-8.
- Os horários usam a hora local do sistema. O backup integrado mantém uma geração.
- O CRC-32 detecta corrupção acidental. Os dados são arquivos locais legíveis por quem tem acesso ao diretório.

## Licença e autoria

Licença MIT, copyright © 2026 Mateus Henrique Bueno de Carvalho. A licença completa está no arquivo [LICENSE](LICENSE).

**Mateus Henrique Bueno de Carvalho**

Estudante de Engenharia de Software na UniEVANGÉLICA.

[GitHub](https://github.com/MateusBueno2034) · [Portfólio](https://mateusbueno2034.github.io/mateus-portfolio/)
