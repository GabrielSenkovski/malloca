// =====================================================================
// disco.cpp - leitura e gravacao de bytes no arquivo-imagem
// Unico arquivo do projeto que usa fseek/fread/fwrite.
//
// Toda funcao comeca com fseek: alem de posicionar no byte certo,
// isso e obrigatorio em C quando se alterna entre fread e fwrite
// no mesmo arquivo.
// =====================================================================
#include "malloca.hpp"
#include <string.h>   // memcmp, memcpy, memset
#include <unistd.h>   // fsync

// Variaveis globais declaradas com extern no malloca.hpp
FILE*      img = NULL;
BootRecord boot;

// Secao 7.1: abre a imagem e compara os bytes 19 a 25 com a assinatura.
// Secao 3: o Boot Record e lido campo por campo, no offset de cada um.
bool abrir_imagem(const char* caminho) {
    uint8_t b[TAM_BLOCO];
    img = fopen(caminho, "r+b");

    bool ok = img != NULL &&
              fread(b, 1, TAM_BLOCO, img) == TAM_BLOCO &&
              memcmp(b + 19, ASSINATURA, 7) == 0;
    if (!ok) {
        printf("Erro: arquivo-imagem inválido ou não formatado com o sistema malloca.\n");  // E01
        if (img != NULL) fclose(img);
        img = NULL;
        return false;
    }

    memcpy(&boot.bytes_por_setor,    b + 0,  2);
    memcpy(&boot.setores_por_bloco,  b + 2,  1);
    memcpy(&boot.setores_reservados, b + 3,  2);
    memcpy(&boot.entradas_root,      b + 5,  2);
    memcpy(&boot.total_setores,      b + 7,  4);
    memcpy(&boot.inicio_lista_livre, b + 11, 4);
    memcpy(&boot.blocos_livres,      b + 15, 4);
    memcpy(&boot.assinatura,         b + 19, 7);
    return true;
}

// Le os 512 bytes do bloco n (secao 1.2: o bloco n comeca no byte n * 512)
void ler_bloco(uint32_t n, void* buf) {
    fseek(img, (long)n * TAM_BLOCO, SEEK_SET);
    fread(buf, TAM_BLOCO, 1, img);
}

// Grava 512 bytes no bloco n
void gravar_bloco(uint32_t n, const void* buf) {
    fseek(img, (long)n * TAM_BLOCO, SEEK_SET);
    fwrite(buf, TAM_BLOCO, 1, img);
}

// Secao 3: monta o bloco 0 campo por campo, no offset de cada um.
// Os bytes 26 a 511 ficam em 0x00.
void gravar_boot() {
    uint8_t b[TAM_BLOCO];
    memset(b, 0, TAM_BLOCO);

    memcpy(b + 0,  &boot.bytes_por_setor,    2);
    memcpy(b + 2,  &boot.setores_por_bloco,  1);
    memcpy(b + 3,  &boot.setores_reservados, 2);
    memcpy(b + 5,  &boot.entradas_root,      2);
    memcpy(b + 7,  &boot.total_setores,      4);
    memcpy(b + 11, &boot.inicio_lista_livre, 4);
    memcpy(b + 15, &boot.blocos_livres,      4);
    memcpy(b + 19, &boot.assinatura,         7);

    gravar_bloco(0, b);
}

// Secao 5.4: a entrada i do Root fica no byte 512 + i * 64
Entrada ler_entrada(int i) {
    Entrada e;
    fseek(img, (long)INICIO_ROOT * TAM_BLOCO + i * 64, SEEK_SET);
    fread(&e, sizeof(Entrada), 1, img);
    return e;
}

void gravar_entrada(int i, Entrada e) {
    fseek(img, (long)INICIO_ROOT * TAM_BLOCO + i * 64, SEEK_SET);
    fwrite(&e, sizeof(Entrada), 1, img);
}

// Preenche os 64 bytes da entrada com 0x00 (status = LIVRE)
void zerar_entrada(int i) {
    Entrada e;
    memset(&e, 0, sizeof(Entrada));
    gravar_entrada(i, e);
}

// Secao 6.1: transforma o bloco em um no livre: 512 bytes zerados + {numero, proximo}
void gravar_no(uint32_t bloco, uint32_t proximo) {
    NoLivre no;
    memset(&no, 0, sizeof(NoLivre));
    no.numero_bloco  = bloco;
    no.proximo_bloco = proximo;
    gravar_bloco(bloco, &no);
}

// Secao 9: garante que a escrita chegou ao disco antes da proxima
void sincronizar() {
    fflush(img);
    fsync(fileno(img));
}
