// =====================================================================
// lista_livre.cpp - lista ligada de blocos livres (D9 a D13)
//
// Cada bloco livre e um no {numero_bloco, proximo_bloco}. Os nos ficam
// em ordem crescente e a lista termina em NULO. A cabeca da lista fica
// em boot.inicio_lista_livre.
//
// Nenhuma funcao daqui chama sincronizar(): quem chama e o comando,
// quando termina a operacao.
// =====================================================================
#include "malloca.hpp"
#include <stdlib.h>   // exit

// D8: uma lista valida tem no maximo total_setores nos. Se passar disso,
// ela tem um ciclo (esta corrompida) e nao ha como continuar.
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

// D8: conta os nos reais da lista (para recalcular blocos_livres)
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

// D8: o bloco b esta na lista livre?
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

// D11 passo 2: procura os primeiros n blocos livres consecutivos.
// Somente leitura: nenhum byte do disco e alterado aqui.
// first_fit(NULO) nunca acha e percorre a lista inteira: e assim que
// o listar descobre o maior trecho contiguo (D17).
ResultadoBusca first_fit(uint32_t n) {
    ResultadoBusca r;
    r.inicio       = NULO;
    r.anterior     = NULO;
    r.proximo_apos = NULO;
    r.maior_trecho = 0;

    if (boot.inicio_lista_livre == NULO) return r;   // disco cheio

    // 2a: comeca pela cabeca da lista
    uint32_t candidato = boot.inicio_lista_livre;
    uint32_t anterior  = NULO;
    uint32_t contador  = 1;
    uint32_t maior     = 1;
    uint32_t voltas    = 0;
    NoLivre  no        = ler_no(candidato);

    // 2b: avanca enquanto nao juntou n blocos e a lista nao acabou
    while (contador < n && no.proximo_bloco != NULO) {
        if (no.proximo_bloco == no.numero_bloco + 1) {
            // blocos vizinhos: a sequencia cresce
            contador++;
            if (contador > maior) maior = contador;
        } else {
            // buraco: a sequencia recomeca no proximo no
            anterior  = no.numero_bloco;
            candidato = no.proximo_bloco;
            contador  = 1;
        }
        voltas++;
        conferir_voltas(voltas);
        no = ler_no(no.proximo_bloco);
    }

    // 2c: se juntou n blocos, o no atual e o ultimo bloco do trecho
    r.maior_trecho = maior;
    if (contador == n) {
        r.inicio       = candidato;
        r.anterior     = anterior;
        r.proximo_apos = no.proximo_bloco;   // guardado antes de os dados sobrescreverem o no
    }
    return r;
}

// D11 passo 3: tira da lista o trecho achado pelo first_fit.
// Usa so os valores guardados em r, sem ler os blocos do trecho.
void desligar(ResultadoBusca r, uint32_t n) {
    if (r.anterior == NULO)
        boot.inicio_lista_livre = r.proximo_apos;   // o trecho era a cabeca
    else
        gravar_no(r.anterior, r.proximo_apos);      // o anterior pula o trecho

    boot.blocos_livres -= n;
    gravar_boot();
}

// D12: devolve os blocos inicio .. inicio+n-1 para a lista, em ordem.
// Se os vizinhos ja estiverem livres, a cadeia se junta a eles sozinha,
// porque a regra "proximo = numero + 1" volta a valer entre eles.
void inserir_cadeia(uint32_t inicio, uint32_t n) {
    uint32_t fim = inicio + n - 1;

    // a) acha o no anterior a cadeia (NULO = entra antes da cabeca)
    //    e o primeiro livre depois dela
    uint32_t anterior = NULO;
    uint32_t proximo  = boot.inicio_lista_livre;
    uint32_t voltas   = 0;

    while (proximo != NULO && proximo < inicio) {
        anterior = proximo;
        proximo  = ler_no(proximo).proximo_bloco;
        voltas++;
        conferir_voltas(voltas);
    }

    // b) grava a cadeia: cada bloco vira um no apontando para o seguinte
    //    e o ultimo aponta para o resto da lista (gravar_no ja zera o bloco)
    for (uint32_t b = inicio; b < fim; b++)
        gravar_no(b, b + 1);
    gravar_no(fim, proximo);

    // c) religa por ultimo, para a lista nunca apontar para uma cadeia incompleta.
    //    Mesma decisao do desligar: cabeca ou no anterior.
    if (anterior == NULO)
        boot.inicio_lista_livre = inicio;   // a cadeia virou a cabeca
    else
        gravar_no(anterior, inicio);        // o anterior aponta para a cadeia

    boot.blocos_livres += n;
    gravar_boot();
}