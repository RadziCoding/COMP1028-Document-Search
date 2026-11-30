/*  
 * COMP1028 Group Coursework - Document Search and Information Retrieval System
 * Members: Chloe Ng Xuet Li (20911931)
          : Mohamed Radzi Bin Mohamed Saleh (20897367)
          : Sofea Mysara Binti Nasrudin (20828091)
          : Hemamalini Athiur Venugopal (20805973)
          : Mohamed Yaish Ali (20798601)
          
 * Sections Overview
 * 1. Constants, structures, globals
 * 2. Tokenizer & file helpers ............... Radzi
 * 3. Inverted index ......................... Chloe
 * 4. Memory cleanup ......................... Sofea
 * 5. Loading and building ................... Sofea
 * 6. Query, ranking and display ............. Chloe
 * 7. Statistics, report, saving index........ Hema
 * 8. Loading Persistent Index ............... Sofea
 * 9. View Document and Benchmarking ......... Yaish
 * 10. Settings and Configuration ............ Yaish
 * 11. Menu and main ......................... Yaish
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>       // FOR: timing index builds and queries (latency) and report timestamps
#include <dirent.h>     // FOR: opening/traversing a folder to discover .txt files
#include <sys/stat.h>   // FOR: stat() and S_ISREG() to check an entry is a regular file

/* ---------------------------------------
        SECTION 1: Constant Variables
   --------------------------------------- */
#define HASH_SIZE 50021     // Prime number: spreads words evenly over the buckets (fewer collisions)
#define MAX_WORD 128        // Max word length (including '\0')
#define MAX_QUERY_TERMS 64  // Max words in one query (the match mask is 64 bits)
#define NAME_LEN 256        // Max filename length
#define PATH_LEN 1024       // Max file path length
#define LINE_LEN 4096       // Buffer size for reading lines of user input

/* ------------------------------------
        SECTION 1: Data Structures
   ------------------------------------ */
typedef struct Posting {
    int doc_id;
    int freq;
    struct Posting *next;
}
Posting;

typedef struct Term {
    char *word;
    int doc_freq;
    Posting *head, *tail;
    struct Term *next;
}
Term;

typedef struct {
    int id;
    char filename[NAME_LEN];
    char path[PATH_LEN];
    long total_terms;
    long unique_terms;
}
Document;

typedef struct {
    Document *docs;
    int count;
    int capacity;
    char folder[512];
}
Collection;

typedef struct {
    Term *buckets[HASH_SIZE];
    long unique_terms;
    long total_postings;
    long total_terms;
}
Index;

typedef struct {
    int doc_id;
    double score;
    uint64_t mask;
}
Result;

/* ------------------------------------
        SECTION 1: Global Variables
   ------------------------------------ */
static Collection collect;
static Index index;
static int index_built = 0;
static int use_stopwords = 1;
static int scoring_mode = 1;    // 1 = term frequency, 2 = TF-IDF
static int max_search_results = 10;

static char last_query[LINE_LEN] = "";
static char last_terms[MAX_QUERY_TERMS][MAX_WORD];
static int last_nterms = 0;
static Result *last_results = NULL;
static int last_count = 0;

static const char *STOPWORDS[] = {"a", "an", "the", "and", "or",
                                  "is", "am", "are", "was", "were",
                                  "i", "you", "he", "she", "it",
                                  "they", "we", "as", "at", "be",
                                  "by", "for", "from", "has", "have",
                                  "had", "in", "on", "its", "of",
                                  "that", "to", "will", "with", NULL};

/* ---------------------------------------------------------
        SECTION 1: Function Prototype / Helper Methods
   --------------------------------------------------------- */

/* ----------------------------------------------
        SECTION 2: Tokenizer & File Helpers
   ---------------------------------------------- */

/* ---------------------------------------
         SECTION 3: Inverted Index
   --------------------------------------- */

/* ---------------------------------------
        SECTION 4: Memory & Cleanup
   --------------------------------------- */

/* ------------------------------------------
        SECTION 5: Loading & Building
   ------------------------------------------ */

/* ----------------------------------------------
         SECTION 6: Query, Ranking & Display
   ---------------------------------------------- */

/* -----------------------------------------------------
        SECTION 7: Statistics, Report, Saving Index
   ----------------------------------------------------- */

/* ----------------------------------------------
        SECTION 8: Loading Persistent Index
   ---------------------------------------------- */

/* -------------------------------------------------
        SECTION 9: View Document & Benchmarking
   ------------------------------------------------- */

/* ------------------------------------------------
        SECTION 10: Settings and Configuration
   ------------------------------------------------ */

/* ----------------------------------------------
              SECTION 11: Menu & Main
   ---------------------------------------------- */
