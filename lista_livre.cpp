// =====================================================================
// lista_livre.cpp - lista ligada de blocos livres (secoes 6 e 7.4 a 7.8)
//
// Cada bloco livre e um no {numero_bloco, proximo_bloco}. Os nos ficam
// em ordem crescente e a lista termina em NULO. A cabeca da lista fica
// em boot.inicio_lista_livre.
//
// Secao 9: depois de cada escrita, sincronizar() (fflush + fsync)
// antes da escrita seguinte.
// =====================================================================
#include "malloca.hpp"
#include <stdlib.h>   // exit

// Secao 7.7: uma lista valida tem no maximo total_setores nos. Se passar
// disso, ela tem um ciclo (esta corrompida) e nao ha como continuar.
static void conferir_voltas(uint32_t voltas) {
    if (voltas > boot.total_setores) {
        printf("Erro: lista de blocos livres corrompida.\n");
        exit(1);
    }
}

// Le o no guardado no bloco b
static NoLivre ler_no(uint32_t b) {
    NoLivre no;
    ler_bloco(b, &no);
    return no;
}

// Secao 7.7: conta os nos reais da lista (para recalcular blocos_livres)
uint32_t contar_livres() {
    uint32_t total = 0;
    uint32_t atual = boot.inicio_lista_livre;

    while (atual != NULO) {
        total++;
        conferir_voltas(total);
        atual = ler_no(atual).proximo_bloco;
    }
    return total;
}

// Secao 7.7: o bloco b esta na lista livre?
bool bloco_na_lista(uint32_t b) {
    uint32_t voltas = 0;
    uint32_t atual  = boot.inicio_lista_livre;

    while (atual != NULO) {
        if (atual == b) return true;
        voltas++;
        conferir_voltas(voltas);
        atual = ler_no(atual).proximo_bloco;
    }
    return false;
}

// Secao 7.4: procura os primeiros n blocos livres consecutivos (first-fit).
// Somente leitura: nenhum byte do disco e alterado aqui.
// Secao 7.8: first_fit(NULO) nunca acha e percorre a lista inteira com o
// mesmo contador, devolvendo o maior trecho livre (0 se a lista estiver vazia).
ResultadoBusca first_fit(uint32_t n) {
    ResultadoBusca r;
    r.inicio       = NULO;
    r.anterior     = NULO;
    r.proximo_apos = NULO;
    r.maior_trecho = 0;

    if (boot.inicio_lista_livre == NULO) return r;   // disco cheio

    // passo 1: comeca pela cabeca da lista
    uint32_t candidato = boot.inicio_lista_livre;
    uint32_t anterior  = NULO;
    uint32_t contador  = 1;
    uint32_t maior     = 1;
    uint32_t voltas    = 0;
    NoLivre  no        = ler_no(candidato);

    // passo 2: avanca enquanto nao juntou n blocos e a lista nao acabou
    while (contador < n && no.proximo_bloco != NULO) {
        if (no.proximo_bloco == no.numero_bloco + 1) {
            // 2.1: blocos vizinhos, a sequencia cresce
            contador++;
            if (contador > maior) maior = contador;
        } else {
            // 2.2: buraco, a sequencia recomeca no proximo no
            anterior  = no.numero_bloco;
            candidato = no.proximo_bloco;
            contador  = 1;
        }
        // 2.3: avanca para o proximo no
        voltas++;
        conferir_voltas(voltas);
        no = ler_no(no.proximo_bloco);
    }

    // passo 3: se juntou n blocos, o no atual e o ultimo bloco do trecho
    r.maior_trecho = maior;
    if (contador == n) {
        r.inicio       = candidato;
        r.anterior     = anterior;
        r.proximo_apos = no.proximo_bloco;   // guardado antes de os dados sobrescreverem o no
    }
    return r;
}

// Secao 7.5: tira da lista o trecho achado pelo first_fit.
// Usa so os valores guardados em r, sem ler os blocos do trecho.
void desligar(ResultadoBusca r, uint32_t n) {
    // itens 1 e 2: uma unica escrita (a cabeca ou o no anterior)
    if (r.anterior == NULO) {
        boot.inicio_lista_livre = r.proximo_apos;   // o trecho era a cabeca
        gravar_boot();
    } else {
        gravar_no(r.anterior, r.proximo_apos);      // o anterior pula o trecho
    }
    sincronizar();

    // item 3
    boot.blocos_livres -= n;
    gravar_boot();
    sincronizar();
}

// Secao 7.6: devolve os blocos inicio .. inicio+n-1 para a lista, em ordem.
// Se os vizinhos ja estiverem livres, a cadeia se junta a eles sozinha,
// porque a regra "proximo = numero + 1" volta a valer entre eles.
void inserir_cadeia(uint32_t inicio, uint32_t n) {
    uint32_t fim = inicio + n - 1;

    // passo 1: cada bloco e zerado e vira um no apontando para o seguinte
    for (uint32_t b = inicio; b <= fim; b++)
        gravar_no(b, b + 1);
    sincronizar();

    // passo 2: acha o ultimo no A com numero < inicio (NULO = entra antes
    // da cabeca) e P, o primeiro livre depois da cadeia
    uint32_t anterior = NULO;
    uint32_t proximo  = boot.inicio_lista_livre;
    uint32_t voltas   = 0;

    while (proximo != NULO && proximo < inicio) {
        anterior = proximo;
        proximo  = ler_no(proximo).proximo_bloco;
        voltas++;
        conferir_voltas(voltas);
    }

    // liga o fim da cadeia ao resto da lista
    gravar_no(fim, proximo);
    sincronizar();

    // religa por ultimo, para a lista nunca apontar para uma cadeia
    // incompleta. Mesma decisao do desligar: cabeca ou no anterior.
    if (anterior == NULO) {
        boot.inicio_lista_livre = inicio;   // 2.1: a cadeia virou a cabeca
        gravar_boot();
    } else {
        gravar_no(anterior, inicio);        // 2.2: o anterior aponta para a cadeia
    }
    sincronizar();

    // passo 3
    boot.blocos_livres += n;
    gravar_boot();
    sincronizar();
}