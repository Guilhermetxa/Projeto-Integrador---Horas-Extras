#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

#define MAX_EMPREGADOS 200
#define MAX_LANCAMENTOS 2000
#define STR_SMALL 64
#define STR_MED 128
#define STR_BIG 256

typedef enum { PENDENTE=0, APROVADO=1, REPROVADO=2, EXPIRADO=3 } Status;

typedef struct {
    int id;                    // identificador interno
    char nome[STR_MED];
    char matricula[STR_SMALL]; // código da empresa
    char cargo[STR_SMALL];
    int ativo;
} Empregado;

typedef struct {
    int id;                // identificador do lançamento
    int empregadoId;       // referência ao Empregado.id
    struct tm data;        // data do trabalho extra (yyyy-mm-dd)
    int minutos;           // duração em minutos
    char motivo[STR_BIG];  // descrição breve
    struct tm criadoEm;    // timestamp de criação
    Status status;         // pendente/aprovado/reprovado/expirado
    char parecer[STR_BIG]; // justificativa do gestor
    struct tm decididoEm;  // timestamp da decisão
} Lancamento;

/* ------- Armazenamento em memória ------- */
static Empregado empregados[MAX_EMPREGADOS];
static Lancamento lancs[MAX_LANCAMENTOS];
static int empCount = 0;
static int lancCount = 0;

/* ------- Configuração de horário de corte ------- */
/* Exemplo didático:
   - Dias úteis: corte às 13:00
   - Fim de semana: tudo deve estar decidido até a sexta às 13:00
*/
static int CORTE_HORA_DIAS_UTEIS = 13;
static int CORTE_MIN = 0;

/* --------- Utilidades de tempo ---------- */
int eh_fim_de_semana(struct tm d) {
    // 0 = domingo, 6 = sábado
    // Em C, tm_wday: 0=domingo .. 6=sábado
    // Mas como recebemos "data" sem wday, vamos normalizar pelo mktime
    d.tm_hour = 12; d.tm_min = 0; d.tm_sec = 0;
    time_t t = mktime(&d);
    struct tm *p = localtime(&t);
    return (p->tm_wday == 0 || p->tm_wday == 6);
}

struct tm zera_hora(struct tm d) {
    d.tm_hour = 0; d.tm_min = 0; d.tm_sec = 0;
    mktime(&d); // normaliza
    return d;
}

struct tm add_dias(struct tm d, int dias) {
    d.tm_hour = 12; // evita problemas de DST
    time_t t = mktime(&d);
    t += (time_t)dias * 24 * 3600;
    struct tm *p = localtime(&t);
    return *p;
}

int parse_data(const char *s, struct tm *out) {
    // Formato: YYYY-MM-DD
    int y, m, d;
    if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) return 0;
    memset(out, 0, sizeof(struct tm));
    out->tm_year = y - 1900;
    out->tm_mon = m - 1;
    out->tm_mday = d;
    out->tm_hour = 12; // hora neutra
    out->tm_min = 0;
    out->tm_sec = 0;
    // normaliza e valida
    time_t t = mktime(out);
    if (t == (time_t)-1) return 0;
    return 1;
}

void str_data(struct tm dt, char *buf, size_t n) {
    strftime(buf, n, "%Y-%m-%d", &dt);
}

void str_data_hora(struct tm dt, char *buf, size_t n) {
    strftime(buf, n, "%Y-%m-%d %H:%M:%S", &dt);
}

/* Retorna o timestamp limite (horário de corte) para um dado "dia de trabalho" */
struct tm cutoff_para_data(struct tm diaTrabalho) {
    // Para dias úteis: corte naquele mesmo dia às 13:00
    // Para fins de semana: corte desloca para a sexta-feira anterior às 13:00
    struct tm d = diaTrabalho;
    time_t t = mktime(&d);
    struct tm *p = localtime(&t);
    int wday = p->tm_wday; // 0=dom,1=seg,..,6=sab

    struct tm corte = *p;
    corte.tm_hour = CORTE_HORA_DIAS_UTEIS;
    corte.tm_min  = CORTE_MIN;
    corte.tm_sec  = 0;

    if (wday == 0) {        // domingo -> volta 2 dias (sexta)
        corte = add_dias(*p, -2);
        corte.tm_hour = CORTE_HORA_DIAS_UTEIS;
        corte.tm_min  = CORTE_MIN;
        corte.tm_sec  = 0;
    } else if (wday == 6) { // sábado -> volta 1 dia (sexta)
        corte = add_dias(*p, -1);
        corte.tm_hour = CORTE_HORA_DIAS_UTEIS;
        corte.tm_min  = CORTE_MIN;
        corte.tm_sec  = 0;
    }
    mktime(&corte);
    return corte;
}

int passou_do_corte(struct tm diaTrabalho, struct tm agora) {
    struct tm corte = cutoff_para_data(diaTrabalho);
    time_t tc = mktime(&corte);
    time_t ta = mktime(&agora);
    return (ta > tc);
}

/* --------- Utilidades gerais ---------- */
int achar_empregado_por_id(int id) {
    for (int i=0; i<empCount; i++) if (empregados[i].ativo && empregados[i].id == id) return i;
    return -1;
}

int achar_empregado_por_matricula(const char *mat) {
    for (int i=0; i<empCount; i++) if (empregados[i].ativo && strcmp(empregados[i].matricula, mat) == 0) return i;
    return -1;
}

int cadastrar_empregado() {
    if (empCount >= MAX_EMPREGADOS) { printf("Limite de empregados atingido.\n"); return -1; }
    Empregado e;
    e.id = (empCount==0?1:empregados[empCount-1].id+1);
    e.ativo = 1;

    printf("Nome: ");
    fgets(e.nome, sizeof(e.nome), stdin); if (e.nome[0]=='\n') fgets(e.nome, sizeof(e.nome), stdin);
    e.nome[strcspn(e.nome, "\n")] = 0;

    printf("Matricula: ");
    fgets(e.matricula, sizeof(e.matricula), stdin);
    e.matricula[strcspn(e.matricula, "\n")] = 0;

    if (achar_empregado_por_matricula(e.matricula) != -1) {
        printf("Matricula ja existente.\n");
        return -1;
    }

    printf("Cargo: ");
    fgets(e.cargo, sizeof(e.cargo), stdin);
    e.cargo[strcspn(e.cargo, "\n")] = 0;

    empregados[empCount++] = e;
    printf("Empregado cadastrado com ID %d\n", e.id);
    return e.id;
}

int registrar_lancamento() {
    if (lancCount >= MAX_LANCAMENTOS) { printf("Limite de lancamentos atingido.\n"); return -1; }

    char mat[STR_SMALL];
    printf("Matricula do empregado: ");
    fgets(mat, sizeof(mat), stdin); if (mat[0]=='\n') fgets(mat, sizeof(mat), stdin);
    mat[strcspn(mat, "\n")] = 0;

    int idxEmp = achar_empregado_por_matricula(mat);
    if (idxEmp < 0) { printf("Empregado nao encontrado.\n"); return -1; }

    char dataStr[STR_SMALL];
    printf("Data do trabalho extra (YYYY-MM-DD): ");
    fgets(dataStr, sizeof(dataStr), stdin);
    dataStr[strcspn(dataStr, "\n")] = 0;

    struct tm data;
    if (!parse_data(dataStr, &data)) { printf("Data invalida.\n"); return -1; }

    int minutos = 0;
    printf("Duracao em minutos: ");
    if (scanf("%d", &minutos)!=1 || minutos<=0) { printf("Valor invalido.\n"); while(getchar()!='\n'); return -1; }
    while(getchar()!='\n'); // limpa buffer

    char motivo[STR_BIG];
    printf("Motivo/atividade: ");
    fgets(motivo, sizeof(motivo), stdin);
    motivo[strcspn(motivo, "\n")] = 0;

    // cria lancamento
    Lancamento L;
    L.id = (lancCount==0?1:lancs[lancCount-1].id+1);
    L.empregadoId = empregados[idxEmp].id;
    L.data = data;
    L.minutos = minutos;
    strncpy(L.motivo, motivo, sizeof(L.motivo));
    time_t agoraT = time(NULL);
    L.criadoEm = *localtime(&agoraT);
    L.status = PENDENTE;
    L.parecer[0] = 0;
    memset(&L.decididoEm, 0, sizeof(struct tm));

    lancs[lancCount++] = L;
    printf("Lancamento criado com ID %d (status: PENDENTE).\n", L.id);
    return L.id;
}

void listar_pendentes() {
    printf("\n--- LANCAMENTOS PENDENTES ---\n");
    int achou = 0;
    time_t agoraT = time(NULL);
    struct tm agora = *localtime(&agoraT);

    for (int i=0; i<lancCount; i++) {
        if (lancs[i].status == PENDENTE) {
            achou = 1;
            char dataBuf[32], criadoBuf[32];
            str_data(lancs[i].data, dataBuf, sizeof(dataBuf));
            str_data_hora(lancs[i].criadoEm, criadoBuf, sizeof(criadoBuf));

            int eidx = achar_empregado_por_id(lancs[i].empregadoId);
            const char *nome = (eidx>=0?empregados[eidx].nome:"<desconhecido>");

            struct tm corte = cutoff_para_data(lancs[i].data);
            char corteBuf[32]; str_data_hora(corte, corteBuf, sizeof(corteBuf));

            printf("#%d | %s | %s | %d min | Emp: %s | Corte: %s | %s\n",
                   lancs[i].id, dataBuf, criadoBuf, lancs[i].minutos, nome, corteBuf,
                   passou_do_corte(lancs[i].data, agora) ? ">> PRAZO EXPIRADO <<" : "");
        }
    }
    if (!achou) printf("(nenhum)\n");
}

void decidir_lancamento() {
    int id;
    printf("ID do lancamento a decidir: ");
    if (scanf("%d", &id)!=1){ while(getchar()!='\n'); return; }
    while(getchar()!='\n');

    int idx = -1;
    for (int i=0;i<lancCount;i++) if (lancs[i].id==id){ idx=i; break; }
    if (idx<0){ printf("Nao encontrado.\n"); return; }

    if (lancs[idx].status != PENDENTE) {
        printf("Lancamento nao esta pendente.\n");
        return;
    }

    time_t agoraT = time(NULL);
    struct tm agora = *localtime(&agoraT);

    if (passou_do_corte(lancs[idx].data, agora)) {
        lancs[idx].status = EXPIRADO;
        lancs[idx].decididoEm = agora;
        printf("Prazo expirado. Lancamento marcado como EXPIRADO.\n");
        return;
    }

    printf("Aprovar (A) ou Reprovar (R)? ");
    char op = 0;
    scanf(" %c", &op); while(getchar()!='\n');
    op = (char)toupper((unsigned char)op);

    printf("Parecer (justificativa): ");
    char parecer[STR_BIG];
    fgets(parecer, sizeof(parecer), stdin);
    parecer[strcspn(parecer, "\n")] = 0;

    lancs[idx].decididoEm = agora;
    strncpy(lancs[idx].parecer, parecer, sizeof(lancs[idx].parecer));
    if (op=='A') {
        lancs[idx].status = APROVADO;
        printf("Lancamento #%d APROVADO.\n", id);
    } else {
        lancs[idx].status = REPROVADO;
        printf("Lancamento #%d REPROVADO.\n", id);
    }
}

void fechar_prazos_expirados() {
    time_t agoraT = time(NULL);
    struct tm agora = *localtime(&agoraT);
    int qtd=0;

    for (int i=0;i<lancCount;i++) {
        if (lancs[i].status==PENDENTE && passou_do_corte(lancs[i].data, agora)) {
            lancs[i].status = EXPIRADO;
            lancs[i].decididoEm = agora;
            qtd++;
        }
    }
    printf("Fechamento executado. %d lancamento(s) marcados como EXPIRADO.\n", qtd);
}

int dentro_periodo(struct tm d, struct tm ini, struct tm fim) {
    time_t td = mktime(&d);
    time_t ti = mktime(&ini);
    time_t tf = mktime(&fim);
    return (td >= ti && td <= tf);
}

void relatorio_por_matricula() {
    char mat[STR_SMALL];
    printf("Matricula: ");
    fgets(mat, sizeof(mat), stdin); if (mat[0]=='\n') fgets(mat, sizeof(mat), stdin);
    mat[strcspn(mat, "\n")] = 0;

    int idxEmp = achar_empregado_por_matricula(mat);
    if (idxEmp<0){ printf("Nao encontrado.\n"); return; }

    char iniStr[STR_SMALL], fimStr[STR_SMALL];
    printf("Periodo inicial (YYYY-MM-DD): ");
    fgets(iniStr, sizeof(iniStr), stdin);
    iniStr[strcspn(iniStr, "\n")] = 0;
    printf("Periodo final   (YYYY-MM-DD): ");
    fgets(fimStr, sizeof(fimStr), stdin);
    fimStr[strcspn(fimStr, "\n")] = 0;

    struct tm ini, fim;
    if (!parse_data(iniStr,&ini) || !parse_data(fimStr,&fim)) { printf("Datas invalidas.\n"); return; }
    ini = zera_hora(ini);
    fim = zera_hora(fim);

    int totalMinAprov = 0, totalMinPend = 0, totalMinReprov = 0, totalMinExp = 0;

    printf("\n--- RELATORIO DE %s (%s a %s) ---\n", empregados[idxEmp].nome, iniStr, fimStr);
    for (int i=0;i<lancCount;i++) {
        if (lancs[i].empregadoId == empregados[idxEmp].id && dentro_periodo(lancs[i].data, ini, fim)) {
            char d[32]; str_data(lancs[i].data, d, sizeof(d));
            const char* st = (lancs[i].status==PENDENTE?"PENDENTE":
                              lancs[i].status==APROVADO?"APROVADO":
                              lancs[i].status==REPROVADO?"REPROVADO":"EXPIRADO");
            printf("%s | %3d min | %s | %s\n", d, lancs[i].minutos, st, lancs[i].motivo);

            if (lancs[i].status==APROVADO) totalMinAprov += lancs[i].minutos;
            else if (lancs[i].status==PENDENTE) totalMinPend += lancs[i].minutos;
            else if (lancs[i].status==REPROVADO) totalMinReprov += lancs[i].minutos;
            else totalMinExp += lancs[i].minutos;
        }
    }
    printf("Totais (minutos): Aprovados=%d | Pendentes=%d | Reprovados=%d | Expirados=%d\n",
           totalMinAprov, totalMinPend, totalMinReprov, totalMinExp);
    printf("Totais (horas):   Aprovados=%.2f | Pendentes=%.2f | Reprovados=%.2f | Expirados=%.2f\n",
           totalMinAprov/60.0, totalMinPend/60.0, totalMinReprov/60.0, totalMinExp/60.0);
}

void listar_empregados() {
    printf("\n--- EMPREGADOS ---\n");
    if (empCount==0){ printf("(nenhum)\n"); return; }
    for (int i=0;i<empCount;i++) {
        if (!empregados[i].ativo) continue;
        printf("ID=%d | Mat=%s | Nome=%s | Cargo=%s\n",
               empregados[i].id, empregados[i].matricula, empregados[i].nome, empregados[i].cargo);
    }
}

void configurar_corte() {
    printf("Hora de corte (dias uteis). Atual: %02d:%02d\n", CORTE_HORA_DIAS_UTEIS, CORTE_MIN);
    int h,m;
    printf("Nova hora (HH MM): ");
    if (scanf("%d %d",&h,&m)!=2 || h<0 || h>23 || m<0 || m>59) { printf("Valor invalido.\n"); while(getchar()!='\n'); return; }
    while(getchar()!='\n');
    CORTE_HORA_DIAS_UTEIS = h; CORTE_MIN = m;
    printf("Corte atualizado para %02d:%02d (dias uteis). Para fins de semana, fecha na sexta %02d:%02d.\n",
           h, m, h, m);
}

void menu() {
    printf("\n==== CONTROLE DE HORAS EXTRAS (Protótipo C) ====\n");
    printf("1. Cadastrar empregado\n");
    printf("2. Registrar lancamento de hora extra\n");
    printf("3. Listar pendentes\n");
    printf("4. Decidir lancamento (gestor)\n");
    printf("5. Fechar prazos expirados agora\n");
    printf("6. Relatorio por matricula e periodo\n");
    printf("7. Listar empregados\n");
    printf("8. Configurar horario de corte\n");
    printf("0. Sair\n");
    printf("Escolha: ");
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0); // flush imediato p/ UX melhor no console
    int op;
    do {
        menu();
        if (scanf("%d", &op)!=1) { break; }
        while(getchar()!='\n'); // limpa '\n'

        switch(op) {
            case 1: cadastrar_empregado(); break;
            case 2: registrar_lancamento(); break;
            case 3: listar_pendentes(); break;
            case 4: decidir_lancamento(); break;
            case 5: fechar_prazos_expirados(); break;
            case 6: relatorio_por_matricula(); break;
            case 7: listar_empregados(); break;
            case 8: configurar_corte(); break;
            case 0: printf("Encerrando...\n"); break;
            default: printf("Opcao invalida.\n"); break;
        }
    } while(op!=0);
    return 0;
}
