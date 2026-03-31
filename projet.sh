#!/bin/bash

# Script pour lancer le programme de calcul avec différentes configurations
# et générer un fichier CSV avec les résultats

# Compilation du programme
gcc -o min_arrays min_arrays.c -pthread -O2

# Nom du fichier de sortie CSV
OUTPUT_FILE="resultats_min_arrays.csv"

# Écriture de l'en-tête du fichier CSV
echo "strategie,nb_threads,migration,temps_ms" > $OUTPUT_FILE

# Fonction pour faire correspondre le numéro de stratégie à son nom
get_strategy_name() {
    case $1 in
        1) echo "cyclique_element" ;;
        2) echo "cyclique_bloc" ;;
        3) echo "farming" ;;
    esac
}

# Tableau des stratégies à tester
STRATEGIES=(1 2 3)

# Tableau du nombre de threads à tester (1, 2, 4, 8, ..., 1024)
THREADS=(1 2 4 8 16 32 64 128 256 512 1024)

# Tableau des options d'affinité à tester
AFFINITIES=(0 1)

# Nombre de cœurs de la machine
NUM_CORES=$(nproc)
echo "Nombre de cœurs détectés: $NUM_CORES"

# Exécution des tests pour chaque configuration
for strategy in "${STRATEGIES[@]}"; do
    strategy_name=$(get_strategy_name $strategy)
    echo "Stratégie: $strategy_name"
    
    for thread in "${THREADS[@]}"; do
        echo "  Nombre de threads: $thread"
        
        for affinity in "${AFFINITIES[@]}"; do
            migration_text="avec_migration"
            if [ $affinity -eq 1 ]; then
                migration_text="sans_migration"
            fi
            echo "    $migration_text"
            
            # Exécution du programme avec une seule mesure (pour simplifier)
            # Le programme exécutera quand même 10 mesures en interne et retournera la moyenne
            ./min_arrays $strategy $thread $affinity > temp_result.txt
            
            # Extraction du temps moyen
            avg_time=$(grep "Temps moyen:" temp_result.txt | awk '{print $3}')
            
            # Ajout du résultat au fichier CSV
            echo "$strategy_name,$thread,$migration_text,$avg_time" >> $OUTPUT_FILE
            
            # Affichage du résultat dans le format souhaité
            echo "    $strategy_name, $thread, $migration_text, $avg_time ms"
        done
    done
done

rm -f temp_result.txt
echo "Mesures terminées. Résultats enregistrés dans $OUTPUT_FILE"

# Affichage d'un résumé des résultats
echo ""
echo "=============== Résumé des résultats ==============="
echo "Les 5 meilleures configurations:"
sort -t, -k4,4n $OUTPUT_FILE | head -n 6 | tail -n 5 | awk -F, '{
    printf "Stratégie: %s, Threads: %s, Migration: %s, Temps: %s ms\n", $1, $2, $3, $4
}'

echo ""
echo "Nombre de cœurs de la machine: $NUM_CORES"
echo "=================================================="