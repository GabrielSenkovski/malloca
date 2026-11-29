// =====================================================================
// malloca.hpp - definicoes compartilhadas do sistema de arquivos malloca
// Alocacao contigua + gerenciamento de blocos livres com lista ligada
//
// Camadas (cada uma so chama a de baixo):
//   main.cpp -> comandos.cpp -> lista_livre.cpp -> disco.cpp
// =====================================================================
#pragma once

#include <stdio.h>    // FILE, fopen, fread, fwrite, fseek
#include <stdint.h>   // uint8_t, uint16_t, uint32_t, uint64_t (tamanho fixo em bytes)

// ---------------------------------------------------------------------
// Layout do disco (D1, D2, D3)
// ---------------------------------------------------------------------
const uint32_t TAM_BLOCO     = 512;          // bytes por bloco (1 setor)
const uint32_t NULO          = 0x000FFFFF;   // ponteiro nulo / fim da lista (D3)
const uint32_t ENTRADAS_ROOT = 256;          // maximo de arquivos (D6)
const uint32_t INICIO_ROOT   = 1;            // Root comeca no bloco 1 (D1)
const uint32_t BLOCOS_ROOT   = 32;           // 256 entradas / 8 por bloco (D1)
const uint32_t INICIO_DADOS  = 33;           // 1 + 32 (D1)

const char ASSINATURA[] = "malloca";         // gravada sem o \0: comparar so 7 bytes (D2)

// ---------------------------------------------------------------------
// Valores do campo status da entrada (D4)
// ---------------------------------------------------------------------
const uint8_t LIVRE     = 0x00;   // entrada livre/removida
const uint8_t VAZIO     = 0x01;   // arquivo de 0 bytes, sem bloco alocado (D7)
const uint8_t OCUPADO   = 0x02;   // arquivo com blocos alocados
const uint8_t CRIANDO   = 0x03;   // copia em andamento (D15)
const uint8_t REMOVENDO = 0x04;   // remocao em andamento (D8, D18)

// ---------------------------------------------------------------------
// Estruturas gravadas no disco
// pack(1): o compilador nao coloca espacos vazios entre os campos,
// assim cada campo fica exatamente no offset das tabelas da especificacao
// ---------------------------------------------------------------------
#pragma pack(push, 1)

struct BootRecord {                // D2: bloco 0 (512 bytes)
    uint16_t bytes_por_setor;      // offset 0
    uint8_t  setores_por_bloco;    // offset 2
    uint16_t setores_reservados;   // offset 3
    uint16_t entradas_root;        // offset 5
    uint32_t total_setores;        // offset 7
    uint32_t inicio_lista_livre;   // offset 11
    uint32_t blocos_livres;        // offset 15
    char     assinatura[7];        // offset 19
    uint8_t  reservado[486];       // offset 26
};

struct Entrada {                   // D4: entrada do Root (64 bytes)
    uint8_t  status;               // offset 0
    char     nome[43];             // offset 1
    char     extensao[4];          // offset 44
    uint32_t bloco_inicial;        // offset 48
    uint32_t tamanho_bytes;        // offset 52
    uint64_t data_hora;            // offset 56 (segundos desde 1970, UTC)
};

struct NoLivre {                   // D9: no da lista livre (512 bytes)
    uint32_t numero_bloco;         // offset 0
    uint32_t proximo_bloco;        // offset 4
    uint8_t  vazio[504];           // offset 8
};

#pragma pack(pop)

// ---------------------------------------------------------------------
// Variaveis globais: cada execucao do programa abre uma unica imagem
// extern = "a variavel existe, mas esta definida em outro arquivo (disco.cpp)"
// ---------------------------------------------------------------------
extern FILE*      img;    // arquivo-imagem aberto
extern BootRecord boot;   // copia do bloco 0 em memoria; salvar com gravar_boot()

// ---------------------------------------------------------------------
// disco.cpp - leitura e gravacao de bytes (unico arquivo que usa fseek)
// ---------------------------------------------------------------------
bool    abrir_imagem(const char* caminho);           // abre e confere a assinatura
void    ler_bloco(uint32_t n, void* buf);            // le 512 bytes do bloco n
void    gravar_bloco(uint32_t n, const void* buf);   // grava 512 bytes no bloco n
void    gravar_boot();                               // salva boot no bloco 0
Entrada ler_entrada(int i);                          // entrada i fica no byte 512 + i*64
void    gravar_entrada(int i, Entrada e);
void    zerar_entrada(int i);                        // 64 bytes em 0x00
void    gravar_no(uint32_t bloco, uint32_t proximo); // zera o bloco e grava o no livre
void    sincronizar();                               // fflush + fsync

// ---------------------------------------------------------------------
// lista_livre.cpp - alocacao e liberacao de blocos
// (so imprime se a lista estiver corrompida, e ai encerra o programa)
// ---------------------------------------------------------------------
struct ResultadoBusca {
    uint32_t inicio;         // primeiro bloco do trecho (NULO se nao achou)
    uint32_t anterior;       // no antes do trecho (NULO se o trecho e a cabeca)
    uint32_t proximo_apos;   // proximo livre depois do trecho
    uint32_t maior_trecho;   // maior sequencia contigua encontrada
};

ResultadoBusca first_fit(uint32_t n);              // D11 passo 2 (so leitura)
                                                   // first_fit(NULO) percorre a lista toda (D17)
void desligar(ResultadoBusca r, uint32_t n);       // D11 passo 3
void inserir_cadeia(uint32_t inicio, uint32_t n);  // D12
bool bloco_na_lista(uint32_t b);                   // D8: o bloco b esta na lista?
uint32_t contar_livres();                          // D8: conta os nos da lista

// ---------------------------------------------------------------------
// comandos.cpp - operacoes do usuario (D14 a D18). Retorno: 0 = ok, 1 = erro
// ---------------------------------------------------------------------
int formatar(const char* imagem, uint32_t setores);
int copiar_para_sa(const char* imagem, const char* origem);
int copiar_para_hd(const char* imagem, const char* nome_sa, const char* destino);
int listar(const char* imagem);
int remover(const char* imagem, const char* nome_sa);