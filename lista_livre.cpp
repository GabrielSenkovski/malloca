// lista_livre.cpp: lista ligada de blocos livres (seções 6, 7.4, 7.5, 7.6 e 7.8 do PDF).
// Cada bloco livre é um nó, em ordem crescente, e a alocação é first-fit.
// As funções que escrevem no disco já chamam sincronizar_disco (fflush + fsync) entre as escritas
// da seção 9, e já atualizam o BootRecord em memória, então quem chama não precisa regravar.
#include "malloca.hpp"
#include <stdio.h>
#include <stdlib.h>

// toda varredura da lista tem um limite de total_setores passos: se estourar, a lista tem um ciclo
static void abortar_lista_corrompida() {
    fprintf(stderr, "Erro: lista de blocos livres corrompida.\n");
    exit(1);
}

// ---------- seção 7.4: localizar trecho contíguo (first-fit, somente leitura) ----------
TrechoEncontrado buscar_trecho_livre(FILE* img, const BootRecord& br, uint32_t n_blocos) {
    TrechoEncontrado t;
    t.encontrou           = false;
    t.bloco_inicial       = BLOCO_NULO;
    t.bloco_anterior      = BLOCO_NULO;
    t.proximo_apos_trecho = BLOCO_NULO;
    t.maior_trecho        = 0;
    if (br.inicio_lista_livre == BLOCO_NULO || n_blocos == 0) return t;   // lista vazia: nada a procurar

    uint32_t candidato = br.inicio_lista_livre;
    uint32_t anterior  = BLOCO_NULO;     // quem aponta para o candidato (BLOCO_NULO = a própria cabeça)
    uint32_t contador  = 1;
    uint32_t maior     = 1;              // nunca é reiniciado
    uint32_t passos    = 0;
    NoListaLivre no = ler_no_livre(img, candidato);

    while (contador < n_blocos && no.proximo_bloco != BLOCO_NULO) {
        if (++passos > br.total_setores) abortar_lista_corrompida(); // até pq é impossible
        if (no.proximo_bloco == no.numero_bloco + 1) {       // blocos consecutivos
            contador++;
            if (contador > maior) maior = contador;
        } 
        else {                                             // buraco: o trecho recomeça no próximo nó
            anterior  = no.numero_bloco;
            candidato = no.proximo_bloco;
            contador  = 1;
        }
        no = ler_no_livre(img, no.proximo_bloco);
    }

    t.maior_trecho = maior;
    if (contador == n_blocos) {
        // o nó em memória é o último bloco do trecho (candidato + N - 1), e o proximo é lido agora,
        // antes de qualquer escrita, porque os dados vão sobrescrever esses blocos (seção 7.4, passo 3.1)
        t.encontrou           = true;
        t.bloco_inicial       = candidato;
        t.bloco_anterior      = anterior;
        t.proximo_apos_trecho = no.proximo_bloco;
    }
    return t;   // se não encontrou, maior_trecho é o maior trecho da lista inteira (usado no E09)
}

// ---------- seção 7.5: reservar trecho (desligar da lista) ----------
// o desligamento é uma única escrita; blocos_livres só é atualizado depois (seção 9.1)
void desligar_trecho_livre(FILE* img, BootRecord& br, const TrechoEncontrado& t, uint32_t n_blocos) {
    if (t.bloco_anterior == BLOCO_NULO) {
        br.inicio_lista_livre = t.proximo_apos_trecho;       // o trecho começava na cabeça
        gravar_boot_record(img, br);
    } 
    else {
        gravar_no_livre(img, t.bloco_anterior, t.bloco_anterior, t.proximo_apos_trecho);
    }
    sincronizar_disco(img);

    br.blocos_livres -= n_blocos;
    gravar_boot_record(img, br);
    sincronizar_disco(img);
}

// ---------- seção 7.6: liberar um trecho (inserir a cadeia mantendo a ordem crescente) ----------
void inserir_trecho_livre(FILE* img, BootRecord& br, uint32_t b_ini, uint32_t n_blocos) {
    uint32_t b_fim = b_ini + n_blocos - 1;

    // passo 1: cada bloco é zerado e regravado como nó (numero_bloco = B, proximo_bloco = B + 1)
    for (uint32_t b = b_ini; b <= b_fim; b++) gravar_no_livre(img, b, b, b + 1);
    sincronizar_disco(img);

    // passo 2: a religação é a última escrita, só depois de os N nós estarem gravados
    if (br.inicio_lista_livre == BLOCO_NULO || b_ini < br.inicio_lista_livre) {
        // antes da cabeça (ou lista vazia): B_fim aponta para a antiga cabeça, depois a cabeça vira B_ini
        gravar_no_livre(img, b_fim, b_fim, br.inicio_lista_livre);
        sincronizar_disco(img);
        br.inicio_lista_livre = b_ini;
        gravar_boot_record(img, br);
    } else {
        // meio ou fim: acha o último nó A com A.numero_bloco < B_ini; P = A.proximo (ou BLOCO_NULO)
        NoListaLivre a = ler_no_livre(img, br.inicio_lista_livre);
        uint32_t passos = 0;
        while (a.proximo_bloco != BLOCO_NULO && a.proximo_bloco < b_ini) {
            if (++passos > br.total_setores) abortar_lista_corrompida();
            a = ler_no_livre(img, a.proximo_bloco);
        }
        gravar_no_livre(img, b_fim, b_fim, a.proximo_bloco);   // B_fim -> P
        sincronizar_disco(img);
        gravar_no_livre(img, a.numero_bloco, a.numero_bloco, b_ini);   // A -> B_ini
    }
    sincronizar_disco(img);

    // passo 3: soma N a blocos_livres
    br.blocos_livres += n_blocos;
    gravar_boot_record(img, br);
    sincronizar_disco(img);
}

// ---------- seção 7.8: maior trecho livre da lista inteira ----------
uint32_t calcular_maior_trecho(FILE* img, const BootRecord& br) {
    if (br.inicio_lista_livre == BLOCO_NULO) return 0;       // disco cheio

    uint32_t contador = 1, maior = 1, passos = 0;
    NoListaLivre no = ler_no_livre(img, br.inicio_lista_livre);
    while (no.proximo_bloco != BLOCO_NULO) {
        if (++passos > br.total_setores) abortar_lista_corrompida();
        if (no.proximo_bloco == no.numero_bloco + 1) {
            contador++;
            if (contador > maior) maior = contador;
        } else {
            contador = 1;
        }
        no = ler_no_livre(img, no.proximo_bloco);
    }
    return maior;
}

// conta os nós reais da lista (usado pela recuperação para recalcular blocos_livres, seção 7.7)
uint32_t contar_nos_livres(FILE* img, const BootRecord& br) {
    if (br.inicio_lista_livre == BLOCO_NULO) return 0;

    uint32_t total = 1;
    NoListaLivre no = ler_no_livre(img, br.inicio_lista_livre);
    while (no.proximo_bloco != BLOCO_NULO) {
        if (++total > br.total_setores) abortar_lista_corrompida();
        no = ler_no_livre(img, no.proximo_bloco);
    }
    return total;
}
