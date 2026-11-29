// =====================================================================
// comandos.cpp - operacoes do usuario (D14 a D18) e recuperacao (D8)
//
// Cada comando abre a imagem, valida tudo o que der antes de gravar
// e, se gravou algo, termina com sincronizar().
// =====================================================================
#include "malloca.hpp"
#include <string.h>   // strcmp, strncmp, strrchr, strlen, memset, memcpy
#include <ctype.h>    // tolower
#include <time.h>     // time, gmtime, strftime

const uint32_t MIN_SETORES = 34;        // D14: boot (1) + root (32) + 1 bloco de dados
const uint32_t MAX_SETORES = 1048575;   // D14: 2^20 - 1

// =====================================================================
// Auxiliares (static: so existem neste arquivo)
// =====================================================================

// N = teto(tamanho / 512), calculado em 64 bits para nao estourar (D8, D11)
static uint64_t blocos_necessarios(uint64_t tamanho) {
    return (tamanho + TAM_BLOCO - 1) / TAM_BLOCO;
}

// Os blocos inicio .. inicio+n-1 estao dentro da area de dados? (D8, D18)
static bool trecho_valido(uint32_t inicio, uint32_t n) {
    uint64_t fim = (uint64_t)inicio + n - 1;
    return n > 0 && inicio >= INICIO_DADOS && fim <= boot.total_setores - 1;
}

// Pergunta (s / n) ao usuario
static bool confirmar(const char* pergunta) {
    char resposta = 'n';
    printf("%s (s / n) ", pergunta);
    if (scanf(" %c", &resposta) != 1) return false;
    return resposta == 's' || resposta == 'S';
}

// D5: letras ASCII sem acento, digitos, hifen e sublinhado
static bool caractere_valido(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '_';
}

// D5: separa "nome.ext" pelo ultimo ponto e confere as regras.
// nome e ext saem completados com 0x00 ate o fim do campo.
static bool separar_nome(const char* texto, char nome[43], char ext[4]) {
    const char* ponto = strrchr(texto, '.');
    if (ponto == NULL) return false;                     // extensao e obrigatoria

    int tam_nome = ponto - texto;
    int tam_ext  = strlen(ponto + 1);
    if (tam_nome < 1 || tam_nome > 42) return false;
    if (tam_ext  < 1 || tam_ext  > 3)  return false;

    // espaco so e permitido no meio do nome
    if (texto[0] == ' ' || texto[tam_nome - 1] == ' ') return false;
    for (int i = 0; i < tam_nome; i++)
        if (!caractere_valido(texto[i]) && texto[i] != ' ') return false;
    for (int i = 0; i < tam_ext; i++)
        if (!caractere_valido(ponto[1 + i])) return false;

    memset(nome, 0, 43);
    memset(ext, 0, 4);
    memcpy(nome, texto, tam_nome);
    memcpy(ext, ponto + 1, tam_ext);
    return true;
}

// D6: indice da entrada ativa (0x01 ou 0x02) com esse nome e extensao, ou -1
static int buscar_arquivo(const char* nome, const char* ext) {
    for (uint32_t i = 0; i < ENTRADAS_ROOT; i++) {
        Entrada e = ler_entrada(i);
        bool ativa = (e.status == VAZIO || e.status == OCUPADO);
        if (ativa && strncmp(e.nome, nome, 43) == 0 && strncmp(e.extensao, ext, 4) == 0)
            return i;
    }
    return -1;
}

// Monta uma entrada nova com a data e hora atuais (UTC)
static Entrada nova_entrada(uint8_t status, const char* nome, const char* ext,
                            uint32_t bloco_inicial, uint32_t tamanho) {
    Entrada e;
    memset(&e, 0, sizeof(Entrada));
    e.status        = status;
    memcpy(e.nome, nome, 43);
    memcpy(e.extensao, ext, 4);
    e.bloco_inicial = bloco_inicial;
    e.tamanho_bytes = tamanho;
    e.data_hora     = (uint64_t)time(NULL);
    return e;
}

// D8: limpa as entradas que ficaram pela metade (0x03 ou 0x04) porque
// o programa parou no meio de uma copia ou remocao.
// Roda no inicio de copiar_para_sa e remover, nunca no listar.
static void recuperar() {
    for (uint32_t i = 0; i < ENTRADAS_ROOT; i++) {
        Entrada e = ler_entrada(i);
        if (e.status != CRIANDO && e.status != REMOVENDO) continue;

        // se a entrada tem blocos validos que nao voltaram para a lista, devolve agora
        uint32_t n = blocos_necessarios(e.tamanho_bytes);
        if (trecho_valido(e.bloco_inicial, n) && !bloco_na_lista(e.bloco_inicial))
            inserir_cadeia(e.bloco_inicial, n);

        zerar_entrada(i);
    }

    // recalcula blocos_livres contando os nos reais da lista
    boot.blocos_livres = contar_livres();
    gravar_boot();
    sincronizar();
}

// D17: compara dois textos ignorando maiusculas/minusculas
static int comparar_sem_caixa(const char* a, const char* b) {
    while (*a != '\0' && tolower(*a) == tolower(*b)) {
        a++;
        b++;
    }
    return tolower(*a) - tolower(*b);
}

// D17: o arquivo a vem antes do b na listagem?
static bool vem_antes(Entrada a, Entrada b) {
    int c = comparar_sem_caixa(a.nome, b.nome);   // 1. nome sem diferenciar maiusculas
    if (c != 0) return c < 0;

    c = strcmp(a.nome, b.nome);                   // 2. empate: maiuscula vem antes
    if (c != 0) return c < 0;

    return strcmp(a.extensao, b.extensao) < 0;    // 3. empate: ordem da extensao
}

// =====================================================================
// D14 - Formatar
// =====================================================================
int formatar(const char* imagem, uint32_t setores) {
    // limites de tamanho
    if (setores < MIN_SETORES) {
        printf("Erro: tamanho mínimo da partição é de 34 setores.\n");
        return 1;
    }
    if (setores > MAX_SETORES) {
        printf("Erro: tamanho máximo da partição é de 1.048.575 setores.\n");
        return 1;
    }

    // confirma antes de apagar uma imagem que ja existe
    FILE* existente = fopen(imagem, "rb");
    if (existente != NULL) {
        fclose(existente);
        printf("Atenção: o arquivo com nome %s já existe e todos os dados serão apagados.\n", imagem);
        if (!confirmar("Deseja continuar?")) return 1;
    }

    img = fopen(imagem, "w+b");
    if (img == NULL) {
        printf("Erro: não foi possível criar o arquivo-imagem '%s'.\n", imagem);
        return 1;
    }

    // Passo 2: Boot Record no bloco 0 (valores da tabela da D2)
    memset(&boot, 0, sizeof(BootRecord));
    boot.bytes_por_setor    = TAM_BLOCO;
    boot.setores_por_bloco  = 1;
    boot.setores_reservados = 1;
    boot.entradas_root      = ENTRADAS_ROOT;
    boot.total_setores      = setores;
    boot.inicio_lista_livre = INICIO_DADOS;
    boot.blocos_livres      = setores - INICIO_DADOS;
    memcpy(boot.assinatura, ASSINATURA, 7);
    gravar_boot();

    // Passo 3: zera o Root (blocos 1 a 32 -> todas as entradas LIVRE)
    uint8_t zeros[TAM_BLOCO];
    memset(zeros, 0, TAM_BLOCO);
    for (uint32_t b = INICIO_ROOT; b < INICIO_DADOS; b++)
        gravar_bloco(b, zeros);

    // Passo 4: cada bloco de dados vira um no apontando para o seguinte
    for (uint32_t b = INICIO_DADOS; b < setores - 1; b++)
        gravar_no(b, b + 1);
    gravar_no(setores - 1, NULO);

    sincronizar();
    printf("Imagem '%s' formatada: %u setores, %u blocos livres.\n",
           imagem, setores, boot.blocos_livres);
    return 0;
}

// =====================================================================
// D15 - Copiar do disco rigido para o sistema de arquivos
// =====================================================================
int copiar_para_sa(const char* imagem, const char* origem) {
    // Passo 1: imagem, arquivo de origem, nome e recuperacao
    if (!abrir_imagem(imagem)) return 1;

    FILE* host = fopen(origem, "rb");
    if (host == NULL) {
        printf("Erro: arquivo de origem '%s' não encontrado no computador.\n", origem);
        return 1;
    }
    fseek(host, 0, SEEK_END);
    uint64_t tamanho = ftell(host);
    fseek(host, 0, SEEK_SET);

    // no sistema de arquivos fica so o nome do arquivo, sem as pastas
    const char* barra = strrchr(origem, '/');
    const char* nome_arquivo = (barra == NULL) ? origem : barra + 1;

    char nome[43], ext[4];
    if (!separar_nome(nome_arquivo, nome, ext)) {
        printf("Erro: nome ou extensão inválidos (o nome deve ter de 1 a 42 caracteres, "
               "a extensão de 1 a 3 caracteres e apenas caracteres ASCII permitidos).\n");
        fclose(host);
        return 1;
    }

    recuperar();

    // Passo 2: arquivo duplicado e primeira entrada livre do Root
    if (buscar_arquivo(nome, ext) != -1) {
        printf("Erro: já existe um arquivo chamado '%s.%s' no sistema de arquivos.\n", nome, ext);
        fclose(host);
        return 1;
    }
    int livre = -1;
    for (uint32_t i = 0; i < ENTRADAS_ROOT && livre == -1; i++)
        if (ler_entrada(i).status == LIVRE) livre = i;
    if (livre == -1) {
        printf("Erro: diretório raiz cheio (limite de 256 arquivos atingido).\n");
        fclose(host);
        return 1;
    }

    // Passo 3: arquivo vazio nao ocupa blocos (D7)
    if (tamanho == 0) {
        gravar_entrada(livre, nova_entrada(VAZIO, nome, ext, NULO, 0));
        sincronizar();
        fclose(host);
        printf("Arquivo '%s.%s' copiado (vazio).\n", nome, ext);
        return 0;
    }

    // Passo 4: espaco total e first-fit (nada foi gravado ate aqui)
    uint64_t n = blocos_necessarios(tamanho);
    if (n > boot.blocos_livres) {
        printf("Erro: espaço livre insuficiente no disco (necessários: %llu blocos; disponíveis: %u blocos).\n",
               (unsigned long long)n, boot.blocos_livres);
        fclose(host);
        return 1;
    }
    ResultadoBusca r = first_fit(n);
    if (r.inicio == NULO) {
        printf("Erro de fragmentação externa: há espaço livre total suficiente, mas o maior trecho "
               "contíguo disponível é de %u blocos (necessários: %llu blocos).\n",
               r.maior_trecho, (unsigned long long)n);
        fclose(host);
        return 1;
    }

    // a partir daqui a ordem das escritas e a da D15: Root (0x03) -> lista -> dados -> Root (0x02)
    Entrada e = nova_entrada(CRIANDO, nome, ext, r.inicio, tamanho);
    gravar_entrada(livre, e);

    // Passo 5: tira os blocos da lista antes de gravar os dados
    desligar(r, n);

    // Passo 6: grava os dados de 512 em 512 bytes. O buffer e zerado
    // antes de cada leitura, entao o ultimo bloco ja sai completado com 0x00.
    uint8_t buffer[TAM_BLOCO];
    for (uint32_t i = 0; i < n; i++) {
        memset(buffer, 0, TAM_BLOCO);
        fread(buffer, 1, TAM_BLOCO, host);
        gravar_bloco(r.inicio + i, buffer);
    }
    fclose(host);

    // Passo 7: a copia terminou
    e.status = OCUPADO;
    gravar_entrada(livre, e);

    sincronizar();
    printf("Arquivo '%s.%s' copiado: %llu bytes nos blocos %u a %llu.\n", nome, ext,
           (unsigned long long)tamanho, r.inicio, (unsigned long long)(r.inicio + n - 1));
    return 0;
}

// =====================================================================
// D16 - Copiar do sistema de arquivos para o disco rigido
// =====================================================================
int copiar_para_hd(const char* imagem, const char* nome_sa, const char* destino) {
    // Passo 1: procura o arquivo no Root
    if (!abrir_imagem(imagem)) return 1;

    char nome[43], ext[4];
    int indice = -1;
    if (separar_nome(nome_sa, nome, ext)) indice = buscar_arquivo(nome, ext);
    if (indice == -1) {
        printf("Erro: arquivo '%s' não encontrado no sistema de arquivos.\n", nome_sa);
        return 1;
    }
    Entrada e = ler_entrada(indice);

    // Passo 2: nao sobrescreve arquivo do computador sem perguntar
    FILE* existente = fopen(destino, "rb");
    if (existente != NULL) {
        fclose(existente);
        printf("Atenção: o arquivo de destino já existe no disco rígido.\n");
        if (!confirmar("Deseja sobrescrever?")) return 1;
    }

    FILE* host = fopen(destino, "wb");
    if (host == NULL) {
        printf("Erro: não foi possível criar '%s'.\n", destino);
        return 1;
    }

    // Passos 3 e 4: arquivo vazio tem n = 0, entao o laco nem roda e o
    // arquivo criado fica com 0 bytes, sem ler a area de dados (D7).
    // No ultimo bloco grava so o que sobra do tamanho, sem o preenchimento.
    uint32_t n = blocos_necessarios(e.tamanho_bytes);
    uint8_t buffer[TAM_BLOCO];
    for (uint32_t i = 0; i < n; i++) {
        ler_bloco(e.bloco_inicial + i, buffer);

        uint32_t bytes = TAM_BLOCO;
        if (i == n - 1) bytes = e.tamanho_bytes - (n - 1) * TAM_BLOCO;
        fwrite(buffer, 1, bytes, host);
    }
    fclose(host);

    printf("Arquivo '%s' copiado para '%s' (%u bytes).\n", nome_sa, destino, e.tamanho_bytes);
    return 0;
}

// =====================================================================
// D17 - Listar
// =====================================================================
int listar(const char* imagem) {
    if (!abrir_imagem(imagem)) return 1;

    // 1. copia as entradas ativas (0x01 e 0x02) para um vetor
    Entrada arquivos[ENTRADAS_ROOT];
    int total = 0;
    for (uint32_t i = 0; i < ENTRADAS_ROOT; i++) {
        Entrada e = ler_entrada(i);
        if (e.status == VAZIO || e.status == OCUPADO) {
            arquivos[total] = e;
            total++;
        }
    }

    // 2. ordena com insertion sort usando o criterio da D17
    for (int i = 1; i < total; i++) {
        Entrada atual = arquivos[i];
        int j = i - 1;
        while (j >= 0 && vem_antes(atual, arquivos[j])) {
            arquivos[j + 1] = arquivos[j];
            j--;
        }
        arquivos[j + 1] = atual;
    }

    // 3. uma linha por arquivo, com a hora de Brasilia (UTC-3, sem horario de verao)
    if (total == 0) printf("O diretório está vazio.\n");

    for (int i = 0; i < total; i++) {
        Entrada e = arquivos[i];

        time_t hora = (time_t)e.data_hora - 3 * 60 * 60;
        char data[32];
        strftime(data, sizeof(data), "%d/%m/%Y às %H:%M", gmtime(&hora));

        if (e.tamanho_bytes == 0)
            printf("%s.%s o arquivo está vazio %s\n", e.nome, e.extensao, data);
        else
            printf("%s.%s %u bytes %s\n", e.nome, e.extensao, e.tamanho_bytes, data);
    }

    // 4. resumo: first_fit(NULO) percorre a lista inteira e devolve o maior trecho
    uint32_t maior = first_fit(NULO).maior_trecho;
    printf("Espaço livre total: %u blocos (%u bytes) | Maior trecho contíguo livre: %u blocos (%u bytes)\n",
           boot.blocos_livres, boot.blocos_livres * TAM_BLOCO, maior, maior * TAM_BLOCO);
    return 0;
}

// =====================================================================
// D18 - Remover
// =====================================================================
int remover(const char* imagem, const char* nome_sa) {
    // 1. imagem, recuperacao e busca no Root
    if (!abrir_imagem(imagem)) return 1;
    recuperar();

    char nome[43], ext[4];
    int indice = -1;
    if (separar_nome(nome_sa, nome, ext)) indice = buscar_arquivo(nome, ext);
    if (indice == -1) {
        printf("Erro: o arquivo %s não existe no sistema de arquivos.\n", nome_sa);
        return 1;
    }
    Entrada e = ler_entrada(indice);

    // 2. arquivo vazio: so apaga a entrada (D7)
    if (e.status == VAZIO || e.tamanho_bytes == 0) {
        zerar_entrada(indice);
        sincronizar();
        printf("Arquivo '%s' removido.\n", nome_sa);
        return 0;
    }

    // 3. confere se o trecho esta dentro da area de dados
    uint32_t n = blocos_necessarios(e.tamanho_bytes);
    if (!trecho_valido(e.bloco_inicial, n)) {
        printf("Erro: entrada do arquivo %s está corrompida.\n", nome_sa);
        return 1;
    }

    // 4. marca como "em remocao" antes de mexer nos blocos (D8)
    e.status = REMOVENDO;
    gravar_entrada(indice, e);

    // 5 e 6. zera os blocos, devolve para a lista e soma em blocos_livres (D12)
    inserir_cadeia(e.bloco_inicial, n);

    // 7. so agora apaga a entrada
    zerar_entrada(indice);

    sincronizar();
    printf("Arquivo '%s' removido (%u blocos liberados).\n", nome_sa, n);
    return 0;
}