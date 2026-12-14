#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

#define TAM_LINHA 128
#define SENSOR_MIN 0
#define SENSOR_MAX 1023

#define TAM_NOME 32

#define FICHEIRO_SENSORES "sensores.csv"
#define CABECALHO_SENSORES "Nome,ganho,desvio,tMin,tMax"
#define CABECALHO_DADOS "sensor,instante,valor"


struct sensor {
    char nome[TAM_NOME];
    double ganho;
    double desvio;
    double gama_min;
    double gama_max;
};

typedef struct sensor sensor;

sensor *sensores = NULL; //array dinâmico

int n_sensores = 0;

struct leitura {
    int sensor_id;
    int instante;
    int valor;
    double temp;
};

typedef struct leitura leitura;

int lerSeq(FILE *df, leitura **leituras); //lê a sequência relevante ao sensor, devolve o número de resultados
int lerFicheiroSensor(char *caminho); //lê o ficheiro de sensores, devolve quantos leu, ou 0 se houverem erros fatais
FILE *abrirDados(void); //pede o nome do ficheiro de dados até o conseguir abrir
int procurarSensor(char *id); //procura o id definido em 'sensores', devolve o índice se existir, -1 se não


void cleanBuffer(void); //limpa o buffer de leitura
double getTemp(sensor *s, int valor); //converte valor do sensor em temperatura
int gama(double temp, sensor *s); //verifica se a temperatura se encontra na gama de valores seguros do sensor específico
int validInput(int input); //verifica se o input está no range do sensor


double media(double array[], int n); //devolve a média dos valores da array que receber
double desvioPadrao(double avg, double array[], int n); //devolve o desvio padrão de uma array, sabendo a média
double minimum(double array[], int n); //devolve o valor mínimo de uma array
double maximum(double array[], int n); //devolve o valor máximo de uma array


void printStartup(void); //imprime a mensagem de inicialização
void printStatsForSensor(leitura leituras[], int n); //imprime as estatísticas de cada sensor, chama 'printStats'
void printResults(leitura leituras[], int n); //imprime os resultados input -> temperatura
void printStats(char *nome, int n, double max, double min, double avg, double dp); //imprime as estatísticas da temperatura



int main(void) {

    leitura *leituras = NULL; //array dinâmico

    n_sensores = lerFicheiroSensor(FICHEIRO_SENSORES);
    if (n_sensores == 0) {
        free(sensores);
        return 1;
    }
    
    FILE *f = abrirDados();
    if (f == NULL) {
        free(sensores);
        return 1;
    }
    

    //printStartup();

    int total = lerSeq(f, &leituras);

    fclose(f);

    if (total < 0) {
        free(leituras);
        free(sensores);
        return 1;
    }
    

    printResults(leituras, total);
    printStatsForSensor(leituras, total);

    free(leituras);
    free(sensores);

    return 0;

}


int lerSeq(FILE *df, leitura **leituras) {
    char linha[TAM_LINHA];
    char nome[TAM_LINHA];
    int total = 0; //leituras guardadas (válidas)
    int capacidade = 0; //# de leituras que cabem no espaço atualmente alocado

    if (fgets(linha, sizeof(linha), df) == NULL) {
        fprintf(stderr, "ERRO: ficheiro de dados vazio\n");
        return -1;
    }
    
    linha[strcspn(linha, "\n")] = '\0';

    if (strcmp(linha, CABECALHO_DADOS) != 0) {
        fprintf(stderr, "ERRO: cabeçalho do ficheiro de dados incorreto (esperado %s)", CABECALHO_DADOS);
        return -1;
    }
    

    while (1) {
        if (fgets(linha, sizeof(linha), df) == NULL) { //lê a linha
            break; //EOF (end of file) acaba a leitura (não dá erros se acabar o ficheiro sem 'FIM')
        }

        linha[strcspn(linha, "\n")] = '\0'; //encontra o fim da linha e substitui por fim de string

        if (sscanf(linha, "%[^,]", nome) != 1) { /* "%[^,]" -> todos os carateres até à primeira vírgula, ou espaço/fim de linha
                                                  *verifica se foi escrito um descritor de sensor, e associa-o a 'nome'
                                                  *(efetivamente verifica se foi premido 'ENTER' sem escrever)*/
            printf("Linha inválida\n");
            continue;
        }
        
        
        if (strcmp(nome, "FIM") == 0) { //verifica se foi escrita a mensagem de terminação
            break;
        }

        int sensor_id = procurarSensor(nome);

        if (sensor_id < 0) {    //verifica se o identificador do sensor foi encontrado
            printf("Sensor desconhecido\n");
            continue;
        }
        
        int instante, valor, pos = 0;
        int input = sscanf(linha, "%*[^,],%d,%d %n", &instante, &valor, &pos); /*associa o resto da linha às variáveis respetivas,
                                                                                *'input' = valor de retorno do sscanf*/

        if (input != 2 || linha[pos] != '\0') { /*deve somente ler valores para 'instante' e 'valor' (sscanf retorna 2)
                                                  *o caractere na posição guardada em pos deve ser terminação de string*/
            printf("Linha inválida\n");
            continue;
        }


        if (validInput(valor) != 1) {      //verifica se o valor dado foi dentro do range do sensor
            printf("Valor medido inválido, deve ser entre 0 e 1023\n");
            continue;
        }

        double temp = getTemp(&sensores[sensor_id], valor);
        if (gama(temp, &sensores[sensor_id]) != 1) {      //verifica se está dentro da gama
            printf("Valor fora da gama\n");
            continue;
        }
        if (total == capacidade) {
            int nova_capacidade;

            if (capacidade == 0) {
                nova_capacidade = 16;
            } else {
                nova_capacidade = capacidade * 2;
            }
            
            leitura *tmp = realloc(*leituras, nova_capacidade * sizeof(leitura));

            if (tmp == NULL) {
                fprintf(stderr, "AVISO: sem memória para guardar mais leituras\n");
            }
            
            *leituras = tmp;
            capacidade = nova_capacidade;
        }
        

        //associação dos valores ao array das leituras definido em 'main'
        (*leituras)[total].sensor_id = sensor_id;
        (*leituras)[total].instante = instante;
        (*leituras)[total].valor = valor;
        (*leituras)[total].temp = temp;
        total++;

        printf("[%s]: %.2f (t=%d)\n", sensores[sensor_id].nome, temp, instante);
    }

    return total;
}

int lerFicheiroSensor(char *caminho) {
    FILE *sf = fopen(caminho, "r");

    if (sf == NULL) {
        fprintf(stderr, "AVISO: ficheiro %s não encontrado\n", caminho);
        return 0;
    }

    char linha[TAM_LINHA];

    if (fgets(linha, sizeof(linha), sf) == NULL) {
        fprintf(stderr, "AVISO: ficheiro %s vazio\n", caminho);
        fclose(sf);
        return 0;
    }

    linha[strcspn(linha, "\n")] = '\0'; //substitui o fim de linha ('\n') por fim de string ('\0')

    if (strcmp(linha, CABECALHO_SENSORES) != 0) {
        fprintf(stderr, "ERRO: cabeçalho de %s incorreto (esperado %s)\n", caminho, CABECALHO_SENSORES);
        fclose(sf);
        return 0;
    }
    
    int n = 0;
    int capacidade = 0; //# de sensores que cabem no espaço atualmente alocado
    int num_linha = 1;

    while (fgets(linha, sizeof(linha), sf) != NULL) {
        
        num_linha++;
        sensor s;
        int pos = 0; 

        int campos = sscanf(linha, "%31[^,],%lf,%lf,%lf,%lf %n", s.nome, &s.ganho, &s.desvio, &s.gama_min, &s.gama_max, &pos);

        if (campos != 5 || linha[pos] != '\0') {
            fprintf(stderr, "AVISO: linha %d de %s mal formatada, descartada\n", num_linha, caminho);
            continue;
        }

        if (n == capacidade) { //array cheio: duplica a capacidade (começa em 4)
            int nova_capacidade;

            if (capacidade == 0) {
                nova_capacidade = 4;
            } else {
                nova_capacidade = capacidade * 2;
            }

            sensor *tmp = realloc(sensores, nova_capacidade * sizeof(sensor)); //guarda numa variável temporária para não perder o ponteiro original, no caso de erro
            
            if (tmp == NULL) {
                fprintf(stderr, "AVISO: sem memória para guardar mais senssores\n");
                fclose(sf);
                return 0;
            }
            
            sensores = tmp;
            capacidade = nova_capacidade;
        }
        

        sensores[n++] = s;
        
    }

    fclose(sf);

    if (n == 0) {
        fprintf(stderr, "AVISO: ficheiro %s não tem sensores válidos\n", caminho);
    }
    
    return n;
    
}

FILE *abrirDados(void) {
    char nome[TAM_LINHA];

    while (1) {
        printf("Nome do ficheiro de dados: ");

        if (fgets(nome, sizeof(nome), stdin) == NULL) {
            return NULL;
        }

        nome[strcspn(nome, "\n")] = '\0';

        FILE *df = fopen(nome, "r");
        if (df != NULL) {
            return df;
        }
        
        printf("Ficheiro não encontrado\n");
        
    }
    
}

int procurarSensor(char *id) {
    for (int i = 0; i < n_sensores; i++) {
        if (strcmp(id, sensores[i].nome) == 0) {
            return i;
        }
    }
    return -1;
}

double getTemp(sensor *s, int valor) {
    return s->ganho * (double)valor / 1023 + s->desvio;
}

void cleanBuffer(void) {
    while(getchar() != '\n');
}

int gama(double temp, sensor *s) {
    if (temp < s->gama_min || temp > s->gama_max) {
        return 0;
    }
    else {
        return 1;
    }

}

int validInput(int input) {
    if (input < SENSOR_MIN || input > SENSOR_MAX) {
        return 0;
    }
    else {
        return 1;
    }
}

double media(double array[], int n) {
    double sum = 0;
    double avg;

    for (int i = 0; i < n; i++) {
        sum += array[i];
    }

    avg = sum / n;

    return avg;
}

double desvioPadrao(double avg, double array[], int n) {
    double numerador = 0;
    double desvio_padrao = 0;

    for (int i = 0; i < n; i++) {
        numerador += pow(array[i] - avg, 2);
    }

    desvio_padrao = sqrt(numerador / n);
    return desvio_padrao;

}

double minimum(double array[], int n) {
    double min = array[0];

    for (int i = 0; i < n; i++) {
        if (array[i] < min) {
            min = array[i];
        }
    }

    return min;
}

double maximum(double array[], int n) {
    double max = array[0];

    for (int i = 0; i < n; i++) {
        if (array[i] > max) {
            max = array[i];
        }
    }

    return max;
}

void printStartup(void) {
    printf("Sistema de Aquisição e Monitorização de Sensores\n");
    printf("Introduza uma leitura no formato SENSOR INSTANTE VALOR, FIM para acabar a leitura\n\n");
}

void printStatsForSensor(leitura leituras[], int n) {
    if (n == 0) {
        return;
    }
    
    double *temps = malloc(n * sizeof(double)); //no máximo n leituras


    if (temps == NULL) {
        fprintf(stderr, "AVISO: sem memória para calcular as estatísticas");
    }
    
    for (int i = 0; i < n_sensores; i++) {      //itera pelos diferentes sensores

        int count = 0;

        for (int j = 0; j < n; j++) {           //itera pelas leituras desse sensor
            if (leituras[j].sensor_id == i) {
                temps[count++] = leituras[j].temp;
            }

        }

        if (count == 0) {
            continue;
        }

        double avg = media(temps, count);
        double max = maximum(temps, count);
        double min = minimum(temps, count);
        double dp = desvioPadrao(avg, temps, count);

        printStats(sensores[i].nome, count, max, min, avg, dp);

    }

}

void printResults(leitura leituras[], int n) {
    printf("\nLeituras registadas (nome instante sensor -> temperatura)\n");

    for (int i = 0; i < n; i++) {
        printf("%s %d: %3d -> %6.2lf\n",
            sensores[leituras[i].sensor_id].nome, /*variável 'nome' do array 'sensores',
                                                   *no índice guardado na variável 'sensor_id' de 'leituras', no índice i */
            leituras[i].instante, 
            leituras[i].valor, 
            leituras[i].temp);
    }

}

void printStats(char *nome, int n, double max, double min, double avg, double dp) {
    printf("\nSensor %s\n", nome);
    printf("Número de valores lidos: %d \n", n);
    printf("Temperatura mínima: %.2lf ºC\n", min);
    printf("Temperatura máxima: %.2lf ºC\n", max);
    printf("Temperatura média: %.2lf ºC\n", avg);
    printf("Desvio-padrão: %.2lf \n", dp);
}