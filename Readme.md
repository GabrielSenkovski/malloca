# malloca — sistema de arquivos simulado

Sistemas Operacionais — UNIOESTE (2026)  
Integrantes: Eric Barbachã Gonçalves, Gabriel Luiz Senkovski, Rafael Loureiro Fockink

Manual de uso para compilar e testar o projeto no Linux. Todo o ambiente foi desenvolvido para Linux; dependências como `fsync` podem não funcionar em outros sistemas.

## Pré-requisitos

Precisa de `g++` com suporte a C++17 e `make`. Em qualquer distribuição baseada em Debian/Ubuntu:

```bash
sudo apt install build-essential
```

## Compilar

Na pasta do projeto (onde estão `main.cpp`, `disco.cpp`, `lista_livre.cpp`, `comandos.cpp` e `malloca.hpp`):

```bash
make
```

Isso gera o executável `./malloca`. Para remover o executável compilado ao final dos testes:

```bash
make clean
```

## Comandos disponíveis

Rodar `./malloca` sem argumentos (ou com argumentos inválidos) mostra a lista de uso:

```bash
./malloca
```

```
Uso:
  ./malloca formatar <arquivo_imagem> <num_setores>
  ./malloca copiar_para_sa <arquivo_imagem> <caminho_origem_hd>
  ./malloca copiar_para_hd <arquivo_imagem> <nome_arquivo_sa> <caminho_destino_hd>
  ./malloca listar <arquivo_imagem>
  ./malloca remover <arquivo_imagem> <nome_arquivo_sa>
```

## Limites e regras

- **Partição:** de `34` a `1.048.575` setores de `512` bytes (`1` bloco reservado para o Boot Record e `32` blocos para o diretório Root; os demais blocos formam a área de dados).
- **Diretório único (Root):** até `256` arquivos.
- **Nomes e extensões:** nome de `1` a `42` caracteres e extensão obrigatória de `1` a `3` caracteres, separados pelo último ponto. Caracteres permitidos: ASCII sem acento (`A-Z`, `a-z`, `0-9`, `-`, `_`); espaço simples é permitido somente no meio do nome (nunca no início, no fim ou na extensão).
- **Diferenciação e caminhos:** o sistema diferencia maiúsculas de minúsculas (`Pedro.txt` ≠ `pedro.txt`). Em `copiar_para_sa`, eventuais pastas do caminho de origem são descartadas e apenas o nome do arquivo é gravado no Root.

## Passo a passo sugerido

Copie e cole os blocos abaixo, um de cada vez, num terminal dentro da pasta do projeto.

### Formatar uma imagem nova

```bash
./malloca formatar disco.img 100
```

Saída esperada:

```
Imagem 'disco.img' formatada: 100 setores, 67 blocos livres.
```

Formatar de novo sobre o mesmo arquivo pede confirmação (digite `s` ou `n`):

```bash
./malloca formatar disco.img 100
```

### Listar um disco vazio

```bash
./malloca listar disco.img
```

```
O diretório está vazio.
Espaço livre total: 67 blocos (34.304 bytes) | Maior trecho contíguo livre: 67 blocos (34.304 bytes)
```

### Copiar arquivos do computador para dentro da imagem

```bash
echo "ola mundo, este eh um teste do malloca!" > teste1.txt
head -c 1500 /dev/urandom > teste2.bin
touch vazio.dat

./malloca copiar_para_sa disco.img teste1.txt
./malloca copiar_para_sa disco.img teste2.bin
./malloca copiar_para_sa disco.img vazio.dat
```

### Listar com arquivos

```bash
./malloca listar disco.img
```

Mostra cada arquivo em ordem alfabética com tamanho (ou `o arquivo está vazio` para arquivos de 0 bytes), data/hora (UTC−3) e o resumo de espaço livre.

### Copiar de volta para o computador (e conferir integridade)

```bash
./malloca copiar_para_hd disco.img teste2.bin saida.bin
diff teste2.bin saida.bin && echo "arquivo idêntico"
```

Se o destino já existir, o programa pede confirmação antes de sobrescrever.

### Remover um arquivo

```bash
./malloca remover disco.img teste2.bin
./malloca listar disco.img
```

Os blocos liberados voltam a aparecer no espaço livre.

## Recuperação automática

Se o programa for interrompido no meio de um `copiar_para_sa` ou `remover`, a entrada correspondente fica marcada como "em criação" ou "em remoção". Na próxima vez que `copiar_para_sa` ou `remover` forem executados, o programa limpa automaticamente essas entradas pendentes (e devolve eventuais blocos retidos) antes de continuar. Os comandos `listar` e `copiar_para_hd` não alteram a imagem e não executam recuperação; caso `formatar` seja interrompido, é necessário formatar a imagem novamente.

## Limpando os testes

```bash
rm -f *.img teste1.txt teste2.bin vazio.dat saida.bin
make clean
```
