// disco.cpp: acesso à imagem. Abre, lê e grava blocos, Boot Record, entradas do Root e nós da lista livre.
// Todos os inteiros no disco são little-endian e ficam desalinhados, então tudo é lido e gravado byte a byte,
// sem cast de struct (seção 3 do PDF).
#include "malloca.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------- escolha da plataforma: deixe UMA das duas linhas abaixo descomentada ----------
#define PLATAFORMA_LINUX_MAC
// #define PLATAFORMA_WINDOWS

// a única diferença entre os sistemas é como forçar a gravação no disco (fsync)
#ifdef PLATAFORMA_WINDOWS
    #include <io.h>                                   // _commit e _fileno
    #define FORCAR_GRAVACAO(f) _commit(_fileno(f))
#else
    #include <unistd.h>                               // fsync e fileno
    #define FORCAR_GRAVACAO(f) fsync(fileno(f))
#endif

// ---------- auxiliares internas (static: só existem neste arquivo) ----------

// como os protótipos do .hpp são void, um erro de E/S aborta o programa aqui mesmo
static void erro_io(const char* msg) {
    fprintf(stderr, "Erro de E/S: %s\n", msg);
    exit(1);
}

// a multiplicação por TAM_BLOCO só acontece aqui, no fseek (seção 6.1)
static void posicionar(FILE* img, uint32_t byte_abs) {
    if (fseek(img, (long)byte_abs, SEEK_SET) != 0) erro_io("fseek falhou");
}

static void escrever_le32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static void escrever_le64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static uint32_t ler_le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t ler_le64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

// ---------- imagem e blocos ----------

// criar = true: "w+b" cria ou zera o arquivo (usado só pelo formatar); false: "r+b" abre o existente
FILE* abrir_imagem(const std::string& caminho, bool criar) {
    return fopen(caminho.c_str(), criar ? "w+b" : "r+b");   // nullptr se falhar, quem chama trata
}

void fechar_imagem(FILE* img) {
    if (img) fclose(img);
}

// fflush esvazia o buffer do stdio e fsync obriga o SO a gravar no disco (usado após cada escrita, seção 9)
void sincronizar_disco(FILE* img) {
    if (fflush(img) != 0) erro_io("fflush falhou");
    if (FORCAR_GRAVACAO(img) != 0) erro_io("fsync falhou");
}

void ler_bloco(FILE* img, uint32_t bloco, uint8_t buf[TAM_BLOCO]) {
    posicionar(img, bloco * TAM_BLOCO);
    if (fread(buf, 1, TAM_BLOCO, img) != TAM_BLOCO) erro_io("leitura de bloco incompleta");
}

void gravar_bloco(FILE* img, uint32_t bloco, const uint8_t buf[TAM_BLOCO]) {
    posicionar(img, bloco * TAM_BLOCO);
    if (fwrite(buf, 1, TAM_BLOCO, img) != TAM_BLOCO) erro_io("escrita de bloco incompleta");
}

// ---------- Boot Record (bloco 0, seção 3) ----------
// offsets: 0 bytes_por_setor(2) | 2 setores_por_bloco(1) | 3 setores_reservados(2) | 5 entradas_root(2)
//          7 total_setores(4) | 11 inicio_lista_livre(4) | 15 blocos_livres(4) | 19 assinatura(7) | 26 reservado(486)

BootRecord ler_boot_record(FILE* img) {
    uint8_t b[TAM_BLOCO];
    ler_bloco(img, 0, b);
    BootRecord br;
    br.bytes_por_setor     = (uint16_t)(b[0] | (b[1] << 8));
    br.setores_por_bloco   = b[2];
    br.setores_reservados  = (uint16_t)(b[3] | (b[4] << 8));
    br.entradas_root       = (uint16_t)(b[5] | (b[6] << 8));
    br.total_setores       = ler_le32(b + 7);
    br.inicio_lista_livre  = ler_le32(b + 11);
    br.blocos_livres       = ler_le32(b + 15);
    memcpy(br.assinatura, b + 19, TAM_ASSINATURA);
    return br;
}

void gravar_boot_record(FILE* img, const BootRecord& br) {
    uint8_t b[TAM_BLOCO];
    memset(b, 0x00, TAM_BLOCO);                       // os 486 bytes finais ficam em 0x00
    b[0] = (uint8_t)(br.bytes_por_setor & 0xFF);
    b[1] = (uint8_t)(br.bytes_por_setor >> 8);
    b[2] = br.setores_por_bloco;
    b[3] = (uint8_t)(br.setores_reservados & 0xFF);
    b[4] = (uint8_t)(br.setores_reservados >> 8);
    b[5] = (uint8_t)(br.entradas_root & 0xFF);
    b[6] = (uint8_t)(br.entradas_root >> 8);
    escrever_le32(b + 7,  br.total_setores);
    escrever_le32(b + 11, br.inicio_lista_livre);
    escrever_le32(b + 15, br.blocos_livres);
    memcpy(b + 19, br.assinatura, TAM_ASSINATURA);
    gravar_bloco(img, 0, b);
}

// compara os bytes 19 a 25 com ASSINATURA (seção 7.1); o chamador responde E01 se der false
bool validar_assinatura(FILE* img) {
    uint8_t b[TAM_BLOCO];
    posicionar(img, 0);
    if (fread(b, 1, TAM_BLOCO, img) != TAM_BLOCO) return false;   // imagem menor que 1 bloco
    return memcmp(b + 19, ASSINATURA, TAM_ASSINATURA) == 0;
}

// ---------- entradas do Root (seção 5.1) ----------
// offsets: 0 status(1) | 1 nome(43) | 44 extensao(4) | 48 bloco_inicial(4) | 52 tamanho_bytes(4) | 56 data_hora(8)

// byte_absoluto(i) = BLOCO_ROOT * TAM_BLOCO + i * TAM_ENTRADA (seção 5.4)
static uint32_t byte_entrada(uint32_t idx) {
    return BLOCO_ROOT * TAM_BLOCO + idx * TAM_ENTRADA;
}

EntradaDiretorio ler_entrada(FILE* img, uint32_t idx) {
    uint8_t b[TAM_ENTRADA];
    posicionar(img, byte_entrada(idx));
    if (fread(b, 1, TAM_ENTRADA, img) != TAM_ENTRADA) erro_io("leitura de entrada incompleta");
    EntradaDiretorio e;
    e.status = b[0];
    memcpy(e.nome, b + 1, 43);
    memcpy(e.extensao, b + 44, 4);
    e.bloco_inicial = ler_le32(b + 48);
    e.tamanho_bytes = ler_le32(b + 52);
    e.data_hora     = ler_le64(b + 56);
    return e;
}

void gravar_entrada(FILE* img, uint32_t idx, const EntradaDiretorio& ent) {
    uint8_t b[TAM_ENTRADA];
    memset(b, 0x00, TAM_ENTRADA);
    b[0] = ent.status;
    memcpy(b + 1, ent.nome, 43);
    memcpy(b + 44, ent.extensao, 4);
    escrever_le32(b + 48, ent.bloco_inicial);
    escrever_le32(b + 52, ent.tamanho_bytes);
    escrever_le64(b + 56, ent.data_hora);
    posicionar(img, byte_entrada(idx));
    if (fwrite(b, 1, TAM_ENTRADA, img) != TAM_ENTRADA) erro_io("escrita de entrada incompleta");
}

// os 64 bytes em 0x00 (status = LIVRE), usado ao remover e na recuperação
void zerar_entrada(FILE* img, uint32_t idx) {
    uint8_t b[TAM_ENTRADA];
    memset(b, 0x00, TAM_ENTRADA);
    posicionar(img, byte_entrada(idx));
    if (fwrite(b, 1, TAM_ENTRADA, img) != TAM_ENTRADA) erro_io("escrita de entrada incompleta");
}

// ---------- nós da lista livre (seção 6.1) ----------
// nos 8 primeiros bytes do próprio bloco: numero_bloco(4) + proximo_bloco(4)

NoListaLivre ler_no_livre(FILE* img, uint32_t bloco) {
    uint8_t b[8];
    posicionar(img, bloco * TAM_BLOCO);
    if (fread(b, 1, 8, img) != 8) erro_io("leitura de nó livre incompleta");   // só os 8 bytes, sem ler o bloco todo
    NoListaLivre n;
    n.numero_bloco  = ler_le32(b);
    n.proximo_bloco = ler_le32(b + 4);
    return n;
}

// zera o bloco inteiro e grava o nó nos 8 primeiros bytes (o bloco livre fica limpo)
void gravar_no_livre(FILE* img, uint32_t bloco, uint32_t num_bloco, uint32_t prox_bloco) {
    uint8_t b[TAM_BLOCO];
    memset(b, 0x00, TAM_BLOCO);
    escrever_le32(b, num_bloco);
    escrever_le32(b + 4, prox_bloco);
    gravar_bloco(img, bloco, b);
}
