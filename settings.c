#include <stdio.h>
//Global variables:
static int max_search_results = 10;
static int scoring_mode = 1;
static int use_stopwords = 1;

/* Change how many results are shown */
static void change_results(void) {

    printf("\nCurrent number of results to be shown: %d\n", max_search_results);

    int new_max = read_int("\nEnter new number of results (1-100): ", 1, 100, max_search_results);

    if (confirm_yes_no("\nConfirm? (Y/N): ")) {
        max_search_results = new_max;
        printf("\nSettings updated.\n");
    }
    else {
        printf("\nNo changes applied.\n");
    }
}

/* Switch between term-frequency and TF-IDF scoring */
static void change_scoring_mode(void) {

    if (scoring_mode == 1) {
        printf("\nCurrent scoring mode: Simple raw term frequency\n");
        printf("This will switch the scoring mode to: " "Term Frequency-Inverse Document Frequency (TF-IDF).\n");
    } 
    else {
        printf("\nCurrent scoring mode: Term Frequency-Inverse Document Frequency (TF-IDF)\n");
        printf("This will switch the scoring mode to: Simple raw term frequency.\n");
    }

    if (confirm_yes_no("\nDo you confirm? (Y/N): ")) {

        if (scoring_mode == 1) {
            scoring_mode = 2;
        } 
        else {
            scoring_mode = 1;
        }

        printf("\nScoring mode successfully changed!\n");

    } 
    else {
        printf("\nNo changes applied.\n");
    }
}

/* Switch stopword removal on or off */
static void change_stopwords(void) {

    if (use_stopwords) {
        printf("\nStopwords are currently: REMOVED (ignored when indexing and searching)\n");

        if (!confirm_yes_no("\nKeep stopwords instead? (Y/N): ")) {
            printf("\nNo changes applied.\n");
            return;
        }
    } 
    else {
        printf("\nStopwords are currently: KEPT (indexed and searchable)\n");

        if (!confirm_yes_no("\nRemove stopwords instead? (Y/N): ")) {
            printf("\nNo changes applied.\n");
            return;
        }
    }

    use_stopwords = !use_stopwords;     // flip 0 <-> 1

    printf("Stopword setting changed.\n");

    // The existing index was built with the old setting, so it must be rebuilt
    if (collection.count > 0) {

        if (confirm_yes_no("The index must be rebuilt for this to take effect. Rebuild now? (Y/N): ")) {
            build_index();
        } 
        else {
            index_built = 0;
            printf("Index marked out of date. " "Choose 'Build index' from the main menu before searching.\n");
        }
    }
}

/* The settings menu */
static void settings(void) {

    int option;

    do {
        printf("\n====Settings====\n");
        printf("1. Change number of results shown\n");
        printf("2. Change scoring mode\n");
        printf("3. Remove / keep stopwords\n");
        printf("4. Return to main menu\n");

        option = read_int("\nPlease enter an option (1-4): ", 1, 4, 4);

        if (option == 1) {
            change_results();
        } 
        else if (option == 2) {
            change_scoring_mode();
        } 
        else if (option == 3) {
            change_stopwords();
        } 
        else {
            printf("Returning to main menu....\n");
        }

    } while (option != 4);
}
