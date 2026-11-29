// essa duas definições abaixo, de ifndef e define, são para evitar que o conteúdo do arquivo
// seja incluído mais de uma vez no mesmo arquivo fonte, isso evita erros de compilação. O nome MALLOCA_HPP 
// é apenas um identificador único
#ifndef MALLOCA_HPP
#define MALLOCA_HPP

// aqui temos as bibliotecas do código: cstdint serve para tipos inteiros com tamanho fixo,
// stdio.h serve para manipulação de arquivos (FILE*, fopen, fseek, fread, fwrite, fflush) e string para caminhos e nomes
#include <cstdint>
#include <stdio.h>
#include <string>

// todas as constantes baseadas na seção 1.3 (Constantes) do nosso PDF
constexpr uint32_t TAM_SETOR          = 512;                              
constexpr uint32_t TAM_BLOCO          = 512;                              
constexpr uint32_t BLOCO_NULO         = 0x000FFFFF;                       
constexpr uint32_t MASCARA_BLOCO_20B  = 0x000FFFFF;                       
constexpr uint32_t TAM_ENTRADA        = 64;                               
constexpr uint32_t ENTRADAS_POR_BLOCO = TAM_BLOCO / TAM_ENTRADA;        // 8 entradas por bloco,   
constexpr uint32_t ENTRADAS_ROOT      = 256;                              
constexpr uint32_t BLOCO_ROOT         = 1;                              // primeiro bloco da root, bloco 1, depois do boot
constexpr uint32_t BLOCOS_ROOT        = ENTRADAS_ROOT / ENTRADAS_POR_BLOCO; // 32
constexpr uint32_t INICIO_DADOS       = BLOCO_ROOT + BLOCOS_ROOT;          // 33 
constexpr uint32_t SETORES_MIN        = 34;          // que representa 1 de boot, 32 de root e 1 de dados                      
constexpr uint32_t SETORES_MAX        = 1048575;                          
constexpr size_t   TAM_ASSINATURA     = 7;                                
constexpr char     ASSINATURA[TAM_ASSINATURA] = {'m', 'a', 'l', 'l', 'o', 'c', 'a'}; 
// tive que tomar a decisão de diminuir a assinatura de 8 para 7 bytes, 
//porque o compilador estava adicionando padding e desalinhando a struct BootRecord, 
//então tive que reduzir para 7 bytes para que ficasse alinhado e sem padding


// enumeração para o status da entrada do diretório (seção 5.2 do PDF)
// ajuda a deixar o código legível em vez de usar números mágicos soltos
// fiz pela leitura mais clara, definir os valores como variavel padrão, e não deixar espalhado como constantes.
enum StatusEntrada : uint8_t {
    LIVRE      = 0x00, 
    VAZIO      = 0x01, 
    OCUPADO    = 0x02, 
    EM_CRIACAO = 0x03, 
    EM_REMOCAO = 0x04  
};

// definição do nosso Boot Record em memória (bloco 0, 512 bytes, seção 3)
// como no disco há campos desalinhados e sem padding, o disco.cpp lê e grava byte a byte em little-endian
struct BootRecord {
    uint16_t bytes_por_setor;             // 512            
    uint8_t  setores_por_bloco;           // 1          
    uint16_t setores_reservados;          // 1          
    uint16_t entradas_root;               // 256         
    uint32_t total_setores;               // S         
    uint32_t inicio_lista_livre;          // 33          
    uint32_t blocos_livres;               // S - 33          
    char     assinatura[TAM_ASSINATURA];            
};

// definição da entrada do diretório Root (64 bytes por arquivo, seção 5.1)
// a entrada do diretório representa um arquivo e contem informações, sobre o arquivo...
struct EntradaDiretorio {
    uint8_t  status;                                
    char     nome[43];                              
    char     extensao[4];                           
    uint32_t bloco_inicial;                         
    uint32_t tamanho_bytes;                         
    uint64_t data_hora;                            
};

// definição do nó da lista livre, armazenado nos primeiros 8 bytes de cada bloco livre (seção 6.1)
// o restante do bloco (504 bytes) fica zerado com 0x00 para manter o bloco limpo
struct NoListaLivre {
    uint32_t numero_bloco;                          
    uint32_t proximo_bloco;                         
};

// estrutura auxiliar usada pela busca first-fit na lista livre (seção 7.4)
// guarda onde o trecho começa, quem aponta para ele, quem vem depois do trecho e o maior trecho visto
struct TrechoEncontrado {
    bool     encontrou;                             
    uint32_t bloco_inicial;                        
    uint32_t bloco_anterior;                       
    uint32_t proximo_apos_trecho;                   
    uint32_t maior_trecho;                          
};


// protótipos de disco.cpp: leitura/escrita da imagem, blocos, Root e nós livres
FILE*            abrir_imagem(const std::string& caminho, bool criar);
void             fechar_imagem(FILE* img);
void             sincronizar_disco(FILE* img);
void             ler_bloco(FILE* img, uint32_t bloco, uint8_t buf[TAM_BLOCO]);
void             gravar_bloco(FILE* img, uint32_t bloco, const uint8_t buf[TAM_BLOCO]);
BootRecord       ler_boot_record(FILE* img);
void             gravar_boot_record(FILE* img, const BootRecord& br);
bool             validar_assinatura(FILE* img);
EntradaDiretorio ler_entrada(FILE* img, uint32_t idx);
void             gravar_entrada(FILE* img, uint32_t idx, const EntradaDiretorio& ent);
void             zerar_entrada(FILE* img, uint32_t idx);
NoListaLivre     ler_no_livre(FILE* img, uint32_t bloco);
void             gravar_no_livre(FILE* img, uint32_t bloco, uint32_t num_bloco, uint32_t prox_bloco);


// protótipos de lista_livre.cpp: manipulação da lista ligada de blocos livres
TrechoEncontrado buscar_trecho_livre(FILE* img, const BootRecord& br, uint32_t n_blocos);
void             desligar_trecho_livre(FILE* img, BootRecord& br, const TrechoEncontrado& t, uint32_t n_blocos);
void             inserir_trecho_livre(FILE* img, BootRecord& br, uint32_t b_ini, uint32_t n_blocos);
uint32_t         calcular_maior_trecho(FILE* img, const BootRecord& br);
uint32_t         contar_nos_livres(FILE* img, const BootRecord& br);


// protótipos de comandos.cpp: recuperação de consistência e comandos do CLI
void recuperar_entradas_transitorias(FILE* img, BootRecord& br);
void cmd_formatar(const std::string& img_path, uint32_t total_setores);
void cmd_copiar_para_sa(const std::string& img_path, const std::string& origem_hd);
void cmd_copiar_para_hd(const std::string& img_path, const std::string& nome_sa, const std::string& destino_hd);
void cmd_listar(const std::string& img_path);
void cmd_remover(const std::string& img_path, const std::string& nome_sa);

#endif
// esse endif finaliza a proteção contra múltiplas inclusões do arquivo, garantindo
// que o conteúdo do arquivo seja incluído apenas uma vez no mesmo arquivo fonte