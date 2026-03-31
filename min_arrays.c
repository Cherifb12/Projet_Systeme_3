#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <sys/time.h>
#include <string.h>
#include <sched.h>
#include <unistd.h>

// Paramètres du programme
#define ARRAY_SIZE 100000000
#define BLOCK_SIZE 2048
#define NUM_MEASURES 10

// Stratégies de répartition
#define STRATEGY_CYCLIC_ELEMENT 1
#define STRATEGY_CYCLIC_BLOCK 2
#define STRATEGY_FARMING 3

// Mutex pour la stratégie farming
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
int next_block = 0;

// Tableaux de données
double *A, *B, *C;

// Structure pour passer les arguments aux threads
typedef struct {
    int thread_id;
    int num_threads;
    int strategy;
    int blocks_processed; // Pour la stratégie farming
    int pin_to_core;     // Activation de l'affinité aux cœurs
} thread_args_t;

// Fonction pour obtenir le temps actuel en microsecondes
long long get_time_usec() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000000 + tv.tv_usec;
}

// Fonction pour initialiser les tableaux avec des valeurs aléatoires
void initialize_arrays() {
    for (int i = 0; i < ARRAY_SIZE; i++) {
        A[i] = (double)rand() / RAND_MAX * 1000.0;
        B[i] = (double)rand() / RAND_MAX * 1000.0;
    }
}

// Fonction exécutée par chaque thread pour la stratégie 1: Répartition cyclique des éléments
void process_cyclic_element(thread_args_t *args) {
    int id = args->thread_id;
    int num_threads = args->num_threads;
    
    for (int i = id; i < ARRAY_SIZE; i += num_threads) {
        C[i] = (A[i] < B[i]) ? A[i] : B[i];
    }
}

// Fonction exécutée par chaque thread pour la stratégie 2: Répartition cyclique des blocs
void process_cyclic_block(thread_args_t *args) {
    int id = args->thread_id;
    int num_threads = args->num_threads;
    int num_blocks = (ARRAY_SIZE + BLOCK_SIZE - 1) / BLOCK_SIZE;
    
    for (int b = id; b < num_blocks; b += num_threads) {
        int start = b * BLOCK_SIZE;
        int end = (start + BLOCK_SIZE < ARRAY_SIZE) ? start + BLOCK_SIZE : ARRAY_SIZE;
        
        for (int i = start; i < end; i++) {
            C[i] = (A[i] < B[i]) ? A[i] : B[i];
        }
    }
}

// Fonction exécutée par chaque thread pour la stratégie 3: Répartition des blocs à la demande
void process_farming(thread_args_t *args) {
    int num_blocks = (ARRAY_SIZE + BLOCK_SIZE - 1) / BLOCK_SIZE;
    int block_id;
    args->blocks_processed = 0;
    
    while (1) {
        // Acquisition du mutex pour obtenir un bloc
        pthread_mutex_lock(&mutex);
        block_id = next_block++;
        pthread_mutex_unlock(&mutex);
        
        // Si tous les blocs ont été traités, on sort de la boucle
        if (block_id >= num_blocks) {
            break;
        }
        
        // Traitement du bloc
        int start = block_id * BLOCK_SIZE;
        int end = (start + BLOCK_SIZE < ARRAY_SIZE) ? start + BLOCK_SIZE : ARRAY_SIZE;
        
        for (int i = start; i < end; i++) {
            C[i] = (A[i] < B[i]) ? A[i] : B[i];
        }
        
        args->blocks_processed++;
    }
}

// Fonction principale exécutée par chaque thread
void *thread_function(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    
    // Affinité du thread à un cœur si demandé
    if (args->pin_to_core) {
        cpu_set_t cpu_set;
        CPU_ZERO(&cpu_set);
        CPU_SET(args->thread_id % sysconf(_SC_NPROCESSORS_ONLN), &cpu_set);

        // Définir l'affinité du thread avec sched_setaffinity
        if (sched_setaffinity(0, sizeof(cpu_set_t), &cpu_set) != 0) {
            perror("Erreur lors de la définition de l'affinité du thread");
            exit(EXIT_FAILURE);
        }
        
        // Afficher le cœur où le thread est exécuté (utile pour le débogage)
        int cpu_id = sched_getcpu();
        printf("Thread %d exécuté sur le CPU %d\n", args->thread_id, cpu_id);
    }
    
    // Exécution de la stratégie appropriée
    switch (args->strategy) {
        case STRATEGY_CYCLIC_ELEMENT:
            process_cyclic_element(args);
            break;
        case STRATEGY_CYCLIC_BLOCK:
            process_cyclic_block(args);
            break;
        case STRATEGY_FARMING:
            process_farming(args);
            break;
    }
    
    return NULL;
}

// Fonction pour exécuter une mesure complète avec une configuration donnée
double run_measure(int strategy, int num_threads, int pin_to_core) {
    pthread_t *threads = malloc(num_threads * sizeof(pthread_t));
    thread_args_t *args = malloc(num_threads * sizeof(thread_args_t));
    
    // Réinitialisation des variables globales pour la stratégie farming
    next_block = 0;
    
    // Création des threads
    long long start_time = get_time_usec();
    
    for (int i = 0; i < num_threads; i++) {
        args[i].thread_id = i;
        args[i].num_threads = num_threads;
        args[i].strategy = strategy;
        args[i].blocks_processed = 0;
        args[i].pin_to_core = pin_to_core;
        
        if (pthread_create(&threads[i], NULL, thread_function, &args[i]) != 0) {
            fprintf(stderr, "Erreur lors de la création du thread %d\n", i);
            exit(EXIT_FAILURE);
        }
    }
    
    // Attente de la fin des threads
    for (int i = 0; i < num_threads; i++) {
        pthread_join(threads[i], NULL);
    }
    
    long long end_time = get_time_usec();
    double elapsed_time = (end_time - start_time) / 1000.0; // Conversion en millisecondes
    
    // Pour la stratégie farming, affichage des statistiques de répartition des blocs
    if (strategy == STRATEGY_FARMING) {
        int min_blocks = args[0].blocks_processed;
        int max_blocks = args[0].blocks_processed;
        
        for (int i = 1; i < num_threads; i++) {
            if (args[i].blocks_processed < min_blocks) {
                min_blocks = args[i].blocks_processed;
            }
            if (args[i].blocks_processed > max_blocks) {
                max_blocks = args[i].blocks_processed;
            }
        }
        
        printf("Farming - Min blocs/thread: %d, Max blocs/thread: %d\n", min_blocks, max_blocks);
    }
    
    free(threads);
    free(args);
    
    return elapsed_time;
}

// Fonction principale
int main(int argc, char *argv[]) {
    if (argc < 4) {
        printf("Usage: %s <stratégie (1-3)> <nb_threads> <affinité (0-1)>\n", argv[0]);
        printf("  Stratégies: 1=Cyclique par élément, 2=Cyclique par bloc, 3=Farming\n");
        printf("  Affinité: 0=Pas d'affinité (avec migration), 1=Affinité aux cœurs (sans migration)\n");
        return EXIT_FAILURE;
    }
    
    // Récupération des paramètres
    int strategy = atoi(argv[1]);
    int num_threads = atoi(argv[2]);
    int pin_to_core = atoi(argv[3]);
    
    // Vérification des paramètres
    if (strategy < 1 || strategy > 3) {
        fprintf(stderr, "Stratégie invalide: doit être entre 1 et 3\n");
        return EXIT_FAILURE;
    }
    
    if (num_threads < 1 || num_threads > 1024) {
        fprintf(stderr, "Nombre de threads invalide: doit être entre 1 et 1024\n");
        return EXIT_FAILURE;
    }
    
    // Allocation des tableaux
    A = malloc(ARRAY_SIZE * sizeof(double));
    B = malloc(ARRAY_SIZE * sizeof(double));
    C = malloc(ARRAY_SIZE * sizeof(double));
    
    if (A == NULL || B == NULL || C == NULL) {
        fprintf(stderr, "Erreur d'allocation mémoire\n");
        return EXIT_FAILURE;
    }
    
    // Initialisation du générateur aléatoire
    srand(time(NULL));
    
    // Affichage des informations de la mesure
    const char* strategy_name;
    switch (strategy) {
        case STRATEGY_CYCLIC_ELEMENT:
            strategy_name = "Cyclique par élément";
            break;
        case STRATEGY_CYCLIC_BLOCK:
            strategy_name = "Cyclique par bloc";
            break;
        case STRATEGY_FARMING:
            strategy_name = "Farming";
            break;
        default:
            strategy_name = "Inconnue";
    }
    
    printf("Début des mesures avec %d threads, stratégie %s, %s migration\n",
           num_threads, strategy_name, pin_to_core ? "sans" : "avec");
    
    // Exécution des mesures
    double total_time = 0.0;
    
    for (int m = 0; m < NUM_MEASURES; m++) {
        // Initialisation des tableaux à chaque mesure
        initialize_arrays();
        
        // Exécution de la mesure
        double elapsed_time = run_measure(strategy, num_threads, pin_to_core);
        total_time += elapsed_time;
        
        printf("Mesure %d: %.2f ms\n", m + 1, elapsed_time);
    }
    
    // Affichage du temps moyen
    printf("Temps moyen: %.2f ms\n", total_time / NUM_MEASURES);
    
    // Libération de la mémoire
    free(A);
    free(B);
    free(C);
    
    return EXIT_SUCCESS;
}