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

/* Read a line of input safely and remove the newline */
static int read_line(const char *prompt, char *buf, size_t size) {

    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }

    // Read input from the user
    if (fgets(buf, (int)size, stdin) == NULL) {
        return 0;
    }

    // Remove the newline character
    size_t n = strlen(buf);

    if (n > 0 && buf[n - 1] == '\n') {
        buf[n - 1] = '\0';
    }

    // If the input is too long, clear the remaining characters
    else {
        int c;

        while ((c = getchar()) != '\n' && c != EOF) {
            // Discard extra characters
        }
    }

    return 1;
}


/* Keep asking until the user enters a valid whole number */
static int read_int(const char *prompt, int lo, int hi, int def) {

    char line[LINE_LEN];

    while (1) {

        // Read input from the user
        if (!read_line(prompt, line, sizeof line)) {
            return def;
        }

        // Convert the input into a number
        char *end;
        long v = strtol(line, &end, 10);

        // Skip spaces and tabs after the number
        while (*end == ' ' || *end == '\t') {
            end++;
        }

        // Check whether the input is a valid number within the range
        if (end != line && *end == '\0') {

            if (v >= lo && v <= hi) {
                return (int)v;
            }
        }

        // Display an error if the input is invalid
        printf(" Invalid input. Please enter a whole number from %d to %d.\n",
               lo, hi);
    }
}


/* Ask the user a Y/N question */
static int confirm_yes_no(const char *prompt) {

    char line[LINE_LEN];

    while (1) {

        // Read the user's answer
        if (!read_line(prompt, line, sizeof line)) {
            return 0;
        }

        // Check whether the answer contains only one character
        if (line[0] != '\0' && line[1] == '\0') {

            // Yes
            if (line[0] == 'Y' || line[0] == 'y') {
                return 1;
            }

            // No
            if (line[0] == 'N' || line[0] == 'n') {
                return 0;
            }
        }

        printf(" Invalid input. Please enter Y or N.\n");
    }
}


/* Check whether a filename ends with .txt */
static int has_txt_extension(const char *name) {

    size_t n = strlen(name);

    // A .txt filename must have at least 5 characters
    if (n < 5) {
        return 0;
    }

    // Find the beginning of the extension
    const char *e = name + n - 4;

    // Check each character of the extension
    if (e[0] != '.') {
        return 0;
    }

    if (tolower((unsigned char)e[1]) != 't') {
        return 0;
    }

    if (tolower((unsigned char)e[2]) != 'x') {
        return 0;
    }

    if (tolower((unsigned char)e[3]) != 't') {
        return 0;
    }

    return 1;
}


/* Read an entire file and store its contents in memory */
static char *read_file(const char *path, long *out_len) {

    // Open the file in binary reading mode
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        return NULL;
    }

    // Move to the end of the file to get its size
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }

    long len = ftell(f);

    if (len < 0) {
        fclose(f);
        return NULL;
    }

    // Return to the beginning of the file
    rewind(f);

    // Allocate memory for the file contents
    char *buf = malloc((size_t)len + 1);

    if (buf == NULL) {
        fclose(f);
        return NULL;
    }

    // Read the file contents
    size_t got = fread(buf, 1, (size_t)len, f);

    // Add the null terminator
    buf[got] = '\0';

    fclose(f);

    // Return the actual number of bytes read
    if (out_len != NULL) {
        *out_len = (long)got;
    }

    return buf;
}


/* Extract and normalize words from text */
static int next_token(const char **p, char *out) {

    const char *s = *p;

    // Skip spaces and punctuation
    while (*s != '\0' && !isalnum((unsigned char)*s)) {
        s++;
    }

    // Check whether there are any words left
    if (*s == '\0') {
        *p = s;
        return 0;
    }

    int n = 0;

    // Read letters and numbers
    while (*s != '\0' && isalnum((unsigned char)*s)) {

        // Convert characters to lowercase
        if (n < MAX_WORD - 1) {
            out[n] = (char)tolower((unsigned char)*s);
            n++;
        }

        s++;
    }

    // End the word with a null character
    out[n] = '\0';

    // Update the position for the next call
    *p = s;

    return 1;
}


/* Check whether a word is a stopword */
static int is_stopword(const char *w) {

    for (int i = 0; STOPWORDS[i] != NULL; i++) {

        if (strcmp(w, STOPWORDS[i]) == 0) {
            return 1;
        }
    }

    return 0;
}


/* Check whether the document collection meets the coursework requirements */
static void validate_collection(int total_docs, long total_words) {

    // Check the minimum number of documents
    if (total_docs < 50) {
        printf("  Note: only %d documents (the coursework collection should have at least 50).\n",
               total_docs);
    }

    // Check the minimum number of words
    if (total_words < 100000) {
        printf("  Note: only %ld words (the coursework collection should have at least 100,000).\n",
               total_words);
    }

    // Check whether both requirements are met
    if (total_docs >= 50 && total_words >= 100000) {
        printf("  Collection meets the minimum size requirements.\n");
    }
}

/* ---------------------------------------
         SECTION 3: Inverted Index
   --------------------------------------- */
// Includes the use of djb2 (For fast data lookup/pinpoint)

// Converts the word into a unique array index
// So the program knows which hash table bucket to look in
static unsigned long hash_word (const char *string) {
        unsigned long hash_value = 5381;     // starting seed from the djb2 algorithm
        while (*string != '\0') {
                hash_value = hash_value * 33 + (unsigned char) *string++;
        }
        return hash_value % HASH_SIZE;
}

// Searches a specific hash table bucket to see if a word is already stored in the index, 
// returning a pointer to it if found
static Term *find_term (const char *word) {
        // Find which bucket index the word belongs in
        unsigned long bucket_index = hash_word(word);

        // Start with the first Term node in that bucket's linked list
        Term *current = index.buckets[bucket_index];
    
        while (current != NULL) {
                // Checking whether the stored word matches the target word
                if (strcmp (current -> word, word) == 0) {
                        return current;
                }
                current = current -> next;  // Move to the next term in the linked list
        }
        return NULL;    // Intended word wasn't found
}

// Looks up a word using find_term and, if it doesn't exist yet, 
// allocate memory for a new Term entry and adds it to the hash table
static Term *find_or_create_term (const char *word, int *created) {
/* Return code: 
            0 = Tell caller a new term wasn't created
            1 = Tell caller a new term was created
            NULL = Out of memory
                    */
        // Check if the word is already in the hash table
        Term *existing_term = find_term(word);

        if (existing_term != NULL) {
                if (created != NULL) {
                        *created = 0;   
                }
                return existing_term;
        }

        // Allocating a new zero-initialised memory for the new Term
        Term *new_term = calloc (1, sizeof *new_term);
        if (new_term == NULL) {
                return NULL;   
        }

        // Copy the word string into the new TermS
        // Allocate memory for the word, including the null terminator
        size_t length = strlen(word) + 1;

        new_term -> word = malloc(length);
        if (new_term -> word == NULL) {
                free (new_term);    // Cleaning up the Term structure before failing
                return NULL;
        }

        memcpy(new_term -> word, word, length);

        // Insert the new Term at the front of its hash bucket's linked list
        unsigned long bucket_index = hash_word(word);
        new_term -> next = index.buckets[bucket_index];
        index.buckets[bucket_index] = new_term;
        index.unique_terms++;

        if (created != NULL) {
                *created = 1;   // Tell caller a new term was created
        }
        return new_term;
}

// Records that a word appeared in a specific document by either increasing the
// frequency count on an existing entry or adding a new Posting node to the word's list
static int add_occurrence (Term *term, int doc_id) {
/* Return code: 
            -1 = Allocation failure
            0 = Existing posting updated
            1 = New posting created
                    */

        // If the last posting is already for this same document, then just add 1 to its frequency
        if (term -> tail != NULL && term -> tail -> doc_id == doc_id) {
                term -> tail -> freq++;
                return 0;  
        }

        // Allocate a new Posting node for this document
        Posting *new_posting = malloc (sizeof *new_posting);
        if (new_posting == NULL) {
                return -1;
        }

        new_posting -> doc_id = doc_id;
        new_posting -> freq = 1;
        new_posting -> next = NULL;

        // Attach the new posting to the end of the Term's posting list
        if (term -> tail != NULL) {
                term -> tail -> next = new_posting;
        }
        else {
                term -> head = new_posting;     // First posting in the list
        }
        term -> tail = new_posting;

        // Update document frequency and global posting counts
        term -> doc_freq++;
        index.total_postings++;

        return 1; 
}

/* ---------------------------------------
        SECTION 4: Memory & Cleanup
   --------------------------------------- */
// Releases the memory used to store the loaded documents and
// resets the document collection state
static void free_collection (void) {

        free_index();
        clear_last_results();
        
        free (collect.docs);

        collect.docs = NULL;
        collect.count = 0;
        collect.capacity = 0;
        collect.folder[0] = '\0';
}

// Wipes out the stored search results from the previous query
// so the program is ready for a fresh search
static void clear_last_results (void) {
        
        free (last_results);
        last_results = NULL;
        last_count = 0;
        last_nterms = 0;
        last_query[0] = '\0';
}

/* ------------------------------------------
        SECTION 5: Loading & Building
   ------------------------------------------ */
// Sort filenames naturally, so 1, 2, 10 instead of 1, 10, 2
static int cmp_docs_by_name(const void *a, const void *b) {
    const char *x = ((const Document *)a)->filename;
    const char *y = ((const Document *)b)->filename;

    const char *s = x;
    const char *t = y;

    while (*s != '\0' && *t != '\0') {

        // If both characters are numbers
        if (isdigit((unsigned char)*s) && isdigit((unsigned char)*t)) {

            // Skip leading zeros
            while (*s == '0') {
                s++;
            }

            while (*t == '0') {
                t++;
            }

            // Remember where each number starts
            const char *s_start = s;
            const char *t_start = t;

            // Move to the end of each number
            while (isdigit((unsigned char)*s)) {
                s++;
            }

            while (isdigit((unsigned char)*t)) {
                t++;
            }

            // Calculate the length of each number
            int len_s = (int)(s - s_start);
            int len_t = (int)(t - t_start);

            // Compare the lengths
            if (len_s < len_t) {
                return -1;
            }

            if (len_s > len_t) {
                return 1;
            }

            // If lengths are equal, compare the numbers
            int result = strncmp(s_start, t_start, len_s);

            if (result != 0) {
                return result;
            }
        }

        // If the characters are not both numbers
        else {

            // Compare the characters directly
            if (*s < *t) {
                return -1;
            }

            if (*s > *t) {
                return 1;
            }

            // Move to the next characters
            s++;
            t++;
        }
    }

    // If one filename is shorter, it comes first
    if (*s == '\0' && *t != '\0') {
        return -1;
    }

    if (*s != '\0' && *t == '\0') {
        return 1;
    }

    // If both are equal, compare the original filenames
    return strcmp(x, y);
}


/* Ask for a folder, find all .txt files and assign them IDs.
   The previous collection is kept if loading fails. */
static void load_collection(void) {

    char folder[512];

    if (!read_line("Enter folder path containing .txt files: ",
                   folder, sizeof folder)) {
        return;
    }

    // Remove trailing spaces
    size_t len = strlen(folder);

    while (len > 0 && isspace((unsigned char)folder[len - 1])) {
        folder[len - 1] = '\0';
        len--;
    }

    // Remove trailing slashes
    while (len > 1 &&
           (folder[len - 1] == '/' || folder[len - 1] == '\\')) {
        folder[len - 1] = '\0';
        len--;
    }

    if (len == 0) {
        printf(" Folder path cannot be empty.\n");
        return;
    }

    // Open the folder
    DIR *d = opendir(folder);

    if (d == NULL) {
        printf(" Cannot open folder '%s'.\n", folder);

        if (collection.count > 0) {
            printf(" Previous collection kept.\n");
        }

        return;
    }

    // Temporary list for the new documents
    Document *docs = NULL;

    int count = 0;
    int capacity = 0;
    int skip_long = 0;
    int skip_notfile = 0;

    struct dirent *e;

    // Read each entry in the folder
    while ((e = readdir(d)) != NULL) {

        // Skip files that do not have a .txt extension
        if (!has_txt_extension(e->d_name)) {
            continue;
        }

        // Skip filenames that are too long
        if (strlen(e->d_name) >= NAME_LEN) {
            skip_long++;
            continue;
        }

        // Create the full file path
        char path[PATH_LEN];

        snprintf(path, sizeof path, "%s/%s", folder, e->d_name);

        // Check whether the entry is a regular file
        struct stat st;

        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
            skip_notfile++;
            continue;
        }

        // Increase the array size when necessary
        if (count >= capacity) {

            int newcap;

            if (capacity == 0) {
                newcap = 64;
            } else {
                newcap = capacity * 2;
            }

            Document *nd = realloc(docs, (size_t)newcap * sizeof *nd);

            if (nd == NULL) {
                printf(" Out of memory.\n");

                free(docs);
                closedir(d);

                return;
            }

            docs = nd;
            capacity = newcap;
        }

        // Add the document to the array
        Document *doc = &docs[count];

        memset(doc, 0, sizeof *doc);

        snprintf(doc->filename, sizeof doc->filename, "%s", e->d_name);
        snprintf(doc->path, sizeof doc->path, "%s", path);

        count++;
    }

    closedir(d);

    // Check whether any documents were found
    if (count == 0) {

        printf(" No .txt files found in '%s'.\n", folder);

        if (collection.count > 0) {
            printf(" Previous collection kept.\n");
        }

        free(docs);
        return;
    }

    // Sort the documents by filename
    qsort(docs, (size_t)count, sizeof *docs, cmp_docs_by_name);

    // Assign an ID to each document
    for (int i = 0; i < count; i++) {
        docs[i].id = i;
    }

    // Replace the previous collection with the new one
    free_index();
    free_collection();
    clear_last_results();

    collection.docs = docs;
    collection.count = count;
    collection.capacity = capacity;

    snprintf(collection.folder, sizeof collection.folder, "%s", folder);

    // Display loading results
    printf(" Found %d .txt document(s) in '%s'.\n", count, folder);

    if (skip_long > 0) {
        printf(" Warning: %d file(s) skipped because the name is too long.\n",
               skip_long);
    }

    if (skip_notfile > 0) {
        printf(" Warning: %d file(s) skipped because they are not regular files.\n",
               skip_notfile);
    }

    printf(" Now choose 'Build Index'.\n");
}


/* Build the index using the loaded collection of documents */
static void build_index(void) {

    // Check whether a collection has been loaded
    if (collection.count == 0) {
        printf(" Load a collection first.\n");
        return;
    }

    // Clear the previous index and search results
    free_index();
    clear_last_results();

    clock_t t0 = clock();

    int skipped = 0;
    int empty = 0;

    long raw_words = 0;
    size_t word_bytes = 0;

    // Process each document
    for (int i = 0; i < collection.count; i++) {

        Document *doc = &collection.docs[i];

        doc->total_terms = 0;
        doc->unique_terms = 0;

        // Read the document
        long len;

        char *text = read_file(doc->path, &len);

        if (text == NULL) {

            printf(" Warning: cannot read '%s' - skipped.\n", doc->filename);

            skipped++;
            continue;
        }

        // Extract words from the document
        const char *p = text;

        char tok[MAX_WORD];

        while (next_token(&p, tok)) {

            raw_words++;

            // Ignore stopwords if stopword removal is enabled
            if (use_stopwords && is_stopword(tok)) {
                continue;
            }

            // Find the word in the index or create a new entry
            int created = 0;

            Term *t = find_or_create_term(tok, &created);

            // Add the document occurrence to the index
            int r = -1;

            if (t != NULL) {
                r = add_occurrence(t, doc->id);
            }

            // Stop if memory allocation fails
            if (r < 0) {

                printf(" Out of memory while indexing '%s'. Index discarded.\n",
                       doc->filename);

                free(text);
                free_index();

                return;
            }

            // Count memory used by newly created words
            if (created == 1) {
                word_bytes += strlen(tok) + 1;
            }

            // Count unique terms in this document
            if (r == 1) {
                doc->unique_terms++;
            }

            // Update total term counts
            doc->total_terms++;
            index.total_terms++;
        }

        free(text);

        // Check whether the document contains any indexable words
        if (doc->total_terms == 0) {

            printf(" Warning: '%s' is empty (no indexable terms).\n",
                   doc->filename);

            empty++;
        }
    }

    // Mark the index as successfully built
    index_built = 1;

    // Calculate the time taken
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;

    // Calculate approximate memory usage
    double mem_kb =
        ((double)sizeof index.buckets
        + (double)index.unique_terms * sizeof(Term)
        + (double)word_bytes
        + (double)index.total_postings * sizeof(Posting)) / 1024.0;

    // Display index statistics
    printf(" Index built in %.4f s\n", secs);

    printf("  Documents    : %d (%d skipped, %d empty)\n",
           collection.count, skipped, empty);

    printf("  Total terms  : %ld\n", index.total_terms);
    printf("  Unique terms : %ld\n", index.unique_terms);
    printf("  Postings     : %ld\n", index.total_postings);
    printf("  Memory used  : %.2f KB\n", mem_kb);

    // Validate the collection
    validate_collection(collection.count, raw_words);
}

/* ----------------------------------------------
         SECTION 6: Query, Ranking & Display
   ---------------------------------------------- */
// To check if a word is already in the terms array
static bool is_duplicate (const char *word, char terms[][MAX_WORD], int count) {
        for (int i = 0; i < count; i++) {
                if (strcmp(terms[i], word) == 0) {
                        return true;
                }
        }
        return false;
}

// Memory allocation
static int alloc_track_arrays (double **scores, uint64_t **masks) {
/* Return code: 
            0 = Failed
            1 = Success
                    */
        *scores = NULL;
        *masks = NULL;

    if (collect.count <= 0) {
        return 1;
    }

    *scores = calloc((size_t)collect.count, sizeof(**scores));
    *masks = calloc((size_t)collect.count, sizeof(**masks));

    if (*scores == NULL || *masks == NULL) {
        free(*scores);
        free(*masks);

        *scores = NULL;
        *masks = NULL;

        return 0;
    }

    return 1;
}

// Counts matching query words inside a single document's text
static void score_document_text (const char *text, int doc_id, char terms[][MAX_WORD], int nterms, double *scores, uint64_t *masks) {
        int frequencies[MAX_QUERY_TERMS] = {0};

    const char *cursor = text;
    char word[MAX_WORD];

    while (next_token(&cursor, word)) {
        for (int i = 0; i < nterms; i++) {
            if (strcmp(word, terms[i]) == 0) {
                frequencies[i]++;
            }
        }
    }

    for (int i = 0; i < nterms; i++) {
        if (frequencies[i] > 0) {
            Term *term = find_term(terms[i]);

            if (term != NULL) {
                scores[doc_id] += term_score(frequencies[i], term->doc_freq);

                masks[doc_id] |= (UINT64_C(1) << i);
            }
        }
    }
}

// Splits the query into unique, valid search terms
static int parse_query (const char *query, char terms[][MAX_WORD]) {
        int unique_count = 0;
        const char *cursor = query;
        char current_word[MAX_WORD];

        while (next_token (&cursor, current_word)) {
                // Skip common filler words if stopword filtering is enabled
                if (use_stopwords && is_stopword (current_word)) {
                        continue;
                }
                if (unique_count >= MAX_QUERY_TERMS) {
                    break;
                }

                if (is_duplicate(current_word, terms, unique_count)) {
                        continue;
                }
                // Add the unique word if there is still room in the array
                        strcpy (terms[unique_count], current_word);
                        unique_count++;
        }
        return unique_count;
}

// Sorts results: Highest score first, then lowest document ID first
static int cmp_result (const void *a, const void *b) {
/* Return code: 
            -1 = 'first' comes before 'second'
            1 = 'second' comes before 'first'
                    */
        const Result *first = (const Result *)a;
        const Result *second = (const Result *)b;
        
        if (first -> score > second -> score) {
                return -1;
        }
        if (first -> score < second -> score) {
                return 1;
        }

        if (first->doc_id < second->doc_id) {
                return -1;
        }

        if (first->doc_id > second->doc_id) {
                return 1;
        }
        return 0;
}

// Calculates the relevance score for a single word in a document
static double term_score (int term_freq, int doc_freq) {

        if (doc_freq <= 0 || collect.count <= 0) {
                return 0.0;
        }

        // Mode 2: Term Frequency-Inverse Document Frequency (TF-IDF)
        if (scoring_mode == 2) {
                double tf_weight = 1.0 + log((double)term_freq);
                double idf_weight = log(1.0 + (double)collect.count / (double)doc_freq);
                return tf_weight * idf_weight;
        }

        // Mode 1 (Default): Simple raw term frequency
        return (double)term_freq;
}

// Result Aggregation & Sorting
// Converts raw score/mask arrays into a compact, sorted array of matched documents
static Result *finalise_results (double *scores, uint64_t *masks, int *count) {

        // Count how many documents matched at least one query term
        int matched_count = 0;
        for (int i = 0; i < collect.count; i++) {
                if (masks[i] != 0) {
                        matched_count++;
                }
        }

        *count = matched_count;
        if (matched_count == 0) {
                return NULL;
        }

        // Allocate memory only for the matched documents
        Result *results = malloc ((size_t)matched_count * sizeof (*results));
        if (!results) {
                *count = -1;
                return NULL;
        }

        // Populate the compact results array
        int result_index = 0;
        for (int i = 0; i < collect.count; i++) {
                if (masks[i] != 0) {
                        results[result_index].doc_id = i;
                        results[result_index].score = scores[i];
                        results[result_index].mask = masks[i];
                        result_index++;
                }
        }

        // Sort results by relevance score
        qsort (results, (size_t)matched_count, sizeof(*results), cmp_result);
        return results;
}

// Inverted Index Search (Fast Retrieval)
// Looks up only the posting lists of the query terms
static Result *search_index (char terms[][MAX_WORD], int nterms, int *count) {

        // Allocate temporary tracking arrays for all documents
        double *scores = NULL;
        uint64_t *masks = NULL;

        if (!alloc_track_arrays (&scores, &masks)) {
                *count = -1;
                return NULL;
        }

        // Look up each search term in the index
        for (int term_index = 0; term_index < nterms; term_index++) {
                Term *term = find_term(terms[term_index]);
                if (!term) {
                        continue;
                }

                // Update scores for every document containing this term
                for (Posting *p = term -> head; p != NULL; p = p -> next) {
                        if (p -> doc_id < 0 || p -> doc_id >= collect.count) { 
                                continue;
                        }

                        scores[p->doc_id] += term_score(p->freq, term->doc_freq);
                        masks[p->doc_id] |= (UINT64_C(1) << term_index);
                }
        }

        // Package, sort, and clean up
        Result *results = finalise_results (scores, masks, count);
        free (scores);
        free (masks);

        return results;
}

// Linear scan search (Benchmarking baseline)
// Re-reads and re-tokenises every document from disk for every query
static Result *search_linear (char terms[][MAX_WORD], int nterms, int *count) {

        // Allocate temporary tracking arrays for all documents
        double *scores = NULL;
        uint64_t *masks = NULL;

        if (!alloc_track_arrays (&scores, &masks)) {
                *count = -1;
                return NULL;
        }

        // Read every file from disk and check its words
        for (int doc_id = 0; doc_id < collect.count; doc_id++) {
                char *file_text = read_file (collect.docs[doc_id].path, NULL);
                if (!file_text) {
                        continue;
                }

                score_document_text (file_text, doc_id, terms, nterms, scores, masks);
                free (file_text);
        }

        // Package, sort, and clean up
        Result *results = finalise_results (scores, masks, count);
        free (scores);
        free (masks);

        return results;
}

// Prints which query terms a document matched (reads the bit mask), e.g. "renewable, energy"
static void print_matched_terms (FILE *out, char terms[][MAX_WORD], int nterms, uint64_t mask) {
    int first = 1;
    for (int i = 0; i < nterms; i++) {
        if (mask & (UINT64_C(1) << i)) {
            fprintf (out, ", ");
        }
              fprintf (out, "%s", terms[i]);
              first = 0;
    }
}

// Prints a formatted table of the top matching search results
// Displays each doc's rank, filename, relevance score, and the specific query terms (capped at the max search results)
static void print_results (FILE *out, char terms[][MAX_WORD], int nterms, Result *results, int count, int max_search_results) {

        // Handle the case where nothing matched
        if (count == 0) {
                fprintf (out, "No documents matched your query. \n");
                return;
        }

        // Decide how many results to display (cap at MAX_SEARCH_RESULTS)
        int num_to_show = count;
        if (num_to_show > max_search_results) {
                num_to_show = max_search_results;
        }

        // Print the summary line and the table headers
        fprintf (out, "%d matching document(s). Showing top %d:\n", count, num_to_show);
        fprintf (out, "%-5s %-30s %-10s %s\n", "Rank", "File", "Score", "Matched terms");

        // Print each matching document row by row
        for (int rank = 0; rank <num_to_show; rank++) {
                Result result = results[rank];
                const char *filename = collect.docs[result.doc_id].filename;

                // Print rank, filename, and score
                fprintf (out, "%-5d %-30.30s %-10.2f", rank + 1, filename, result.score);

                // Print the matched query terms at the end of the row
                print_matched_terms (out, terms, nterms, result.mask);
                fprintf (out, "\n");
        }
}

// Handles user input, runs the seaarch, times it, and saves the resultsfor reporting
static void do_search (void) {

        // Clear previous search results before starting a new search
        clear_last_results();
        
        // Make sure the search index is ready before seaarching
        if (!index_built) {
                printf ("Build or load the index first. \n");
                return;
        }
        // Read the search query from the user 
        char raw_query[LINE_LEN];
        printf("Enter search query: ");

        if (fgets(raw_query, sizeof(raw_query), stdin) == NULL) {
                return;
        }

        raw_query[strcspn(raw_query, "\n")] = '\0';
        
        // Clean and split the query into unique search terms
        char query_terms[MAX_QUERY_TERMS][MAX_WORD];
        int term_count = parse_query(raw_query, query_terms);

        if (term_count == 0) {
                printf ("Query is empty (or contains only stopwords/punctuation). \n");
                return;
        }

        // Display the cleaned search terms
        printf ("Normalised query terms: ");
        for (int i = 0; i < term_count; i++) {
                printf (" %s", query_terms[i]);
        }
        printf ("\n");

        // Run the search and measure how long it takes in miliseconds
        clock_t start_time = clock();
        int result_count = 0;
        Result *search_results = search_index (query_terms, term_count, &result_count);

        if (search_results == NULL && result_count == -1) {
                printf("Error: Memory allocation failed.\n");
                return;
        }
        
        clock_t end_time = clock();

        double elapsed_ms = 1000.0 * (double)(end_time - start_time) / CLOCK_PER_SEC;

        // Print the top results and the search duration
        print_results (stdout, query_terms, term_count, search_results, result_count, max_search_results);
        printf ("Search time: %.4f ms\n", elapsed_ms);

        // Save the results and query details in case the user generates a report later
        free (last_results);
        last_results = search_results;
        last_count = result_count;
        last_nterms = term_count;

        for (int i = 0; i < term_count; i++) {
                strcpy (last_terms[i], query_terms [i]);
        }
        snprintf (last_query, sizeof(last_query), "%s", raw_query);
}

/* -----------------------------------------------------
        SECTION 7: Statistics, Report, Saving Index
   ----------------------------------------------------- */

/* Write collection statistics to a file or the screen */
static void write_stats(FILE *out, int all_docs) {

    fprintf(out, "=== Collection statistics ===\n");
    fprintf(out, "Folder: %s\n", collection.folder);
    fprintf(out, "Documents: %d\n", collection.count);

    // Display whether stopwords are removed or kept
    if (use_stopwords) {
        fprintf(out, "Stopwords: removed\n");
    } else {
        fprintf(out, "Stopwords: kept\n");
    }

    // Display index statistics if the index has been built
    if (index_built) {

        fprintf(out, "Total terms: %ld\n", index.total_terms);
        fprintf(out, "Unique terms: %ld\n", index.unique_terms);
        fprintf(out, "Posting entries: %ld\n", index.total_postings);

        // Calculate average postings per term
        if (index.unique_terms > 0) {

            double average = (double)index.total_postings /
                             (double)index.unique_terms;

            fprintf(out, "Average postings per term: %.2f\n", average);
        }
    }

    else {
        fprintf(out, "Index not built yet.\n");
    }

    // Display document information
    fprintf(out, "\n%-5s %-30s %-12s %s\n",
            "ID", "File", "Total terms", "Unique terms");

    int lim;

    // Decide how many documents to display
    if (all_docs) {
        lim = collection.count;
    } else {
        if (collection.count < 20) {
            lim = collection.count;
        } else {
            lim = 20;
        }
    }

    // Print document information
    for (int i = 0; i < lim; i++) {

        fprintf(out, "%-5d %-30.30s %-12ld %ld\n",
                collection.docs[i].id,
                collection.docs[i].filename,
                collection.docs[i].total_terms,
                collection.docs[i].unique_terms);
    }

    // Inform the user if some documents are not displayed
    if (lim < collection.count) {

        fprintf(out, "...(%d more; full list is in the saved report)\n",
                collection.count - lim);
    }

    // Analyse the collection after the index has been built
    if (index_built && collection.count > 0) {

        fprintf(out, "\n=== Collection analysis ===\n");

        long total_doc_terms = 0;
        long total_doc_unique = 0;

        int largest_doc = 0;

        // Calculate total terms and find the largest document
        for (int i = 0; i < collection.count; i++) {

            total_doc_terms += collection.docs[i].total_terms;
            total_doc_unique += collection.docs[i].unique_terms;

            // Check whether this document is larger
            if (collection.docs[i].total_terms >
                collection.docs[largest_doc].total_terms) {

                largest_doc = i;
            }
        }

        // Display the largest document
        if (total_doc_terms == 0) {

            fprintf(out, "Largest document: all documents are empty.\n");
        }

        else {

            fprintf(out, "Largest document: %s (%ld terms)\n",
                    collection.docs[largest_doc].filename,
                    collection.docs[largest_doc].total_terms);
        }

        // Calculate average terms per document
        double average_terms = (double)total_doc_terms / collection.count;

        fprintf(out, "Average terms per document: %.2f\n",
                average_terms);

        // Calculate average unique terms per document
        double average_unique = (double)total_doc_unique / collection.count;

        fprintf(out, "Average unique terms per document: %.2f\n",
                average_unique);

        // Calculate vocabulary density
        if (total_doc_terms > 0) {

            double density = 100.0 * (double)total_doc_unique /
                             (double)total_doc_terms;

            fprintf(out, "Vocabulary density: %.2f%%\n", density);
        }
    }
}


/* Display collection statistics on the screen */
static void show_statistics(void) {

    // Check whether a collection has been loaded
    if (collection.count == 0) {

        printf(" Load a collection first.\n");
        return;
    }

    // Display only the first 20 documents
    write_stats(stdout, 0);
}


/* Save collection statistics and the last search results to a report */
static void save_report(void) {

    // Check whether a collection has been loaded
    if (collection.count == 0) {

        printf(" Load a collection first.\n");
        return;
    }

    // Open the report file
    FILE *f = fopen("report.txt", "w");

    if (f == NULL) {

        printf(" Cannot write report.txt.\n");
        return;
    }

    // Get the current time
    time_t now = time(NULL);

    // Write the report title and generation time
    fprintf(f, "COMP1028 Search Engine Report\n");
    fprintf(f, "Generated: %s\n", ctime(&now));

    // Write all collection statistics
    write_stats(f, 1);

    // Write the last search information
    fprintf(f, "\n=== Last search ===\n");

    if (last_query[0] == '\0') {

        fprintf(f, "(no search performed yet)\n");
    }

    else {

        fprintf(f, "Query: %s\n", last_query);

        // Display the scoring method
        if (scoring_mode == 2) {
            fprintf(f, "Scoring: TF-IDF\n");
        } else {
            fprintf(f, "Scoring: term frequency\n");
        }

        // Write the search results
        print_results(f, last_terms, last_nterms,
                      last_results, last_count, max_search_results);
    }

    // Check whether any writing errors occurred
    if (ferror(f)) {

        printf(" An error occurred while writing the report.\n");

        fclose(f);
        return;
    }

    // Close the report file
    if (fclose(f) != 0) {

        printf(" Warning: report may not have been saved completely.\n");
        return;
    }

    printf(" Saved to report.txt\n");
}


/* Save the index and its document information to index.dat

   File format:
   COMP1028IDX 1
   STOPWORDS <0|1>
   DOCS <n>
   <id> <total_terms> <unique_terms> <filename> <path>
   TERMS <m>
   <word> <doc_freq> <doc_id>:<freq> ...
*/
static void save_index(void) {

    // Check whether the index has been built
    if (!index_built) {

        printf(" Nothing to save: build the index first.\n");
        return;
    }

    // Open the index file
    FILE *f = fopen("index.dat", "w");

    if (f == NULL) {

        printf(" Cannot write index.dat.\n");
        return;
    }

    // Save the index header and collection information
    fprintf(f, "COMP1028IDX 1\n");
    fprintf(f, "STOPWORDS %d\n", use_stopwords);
    fprintf(f, "DOCS %d\n", collection.count);

    // Save information about each document
    for (int i = 0; i < collection.count; i++) {

        fprintf(f, "%d\t%ld\t%ld\t%s\t%s\n",
                collection.docs[i].id,
                collection.docs[i].total_terms,
                collection.docs[i].unique_terms,
                collection.docs[i].filename,
                collection.docs[i].path);
    }

    // Save the number of unique terms
    fprintf(f, "TERMS %ld\n", index.unique_terms);

    // Save every term in the index
    for (int b = 0; b < HASH_SIZE; b++) {

        Term *t = index.buckets[b];

        while (t != NULL) {

            // Save the word and its document frequency
            fprintf(f, "%s %d", t->word, t->doc_freq);

            // Save the posting list for this word
            Posting *p = t->head;

            while (p != NULL) {

                fprintf(f, " %d:%d", p->doc_id, p->freq);

                p = p->next;
            }

            fprintf(f, "\n");

            // Move to the next term
            t = t->next;
        }
    }

    // Check whether any writing errors occurred
    if (ferror(f)) {

        printf(" An error occurred while saving the index.\n");

        fclose(f);
        return;
    }

    // Close the index file
    if (fclose(f) != 0) {

        printf(" Warning: index may not have been saved completely.\n");
        return;
    }

    printf(" Index saved to index.dat\n");
}

/* ----------------------------------------------
        SECTION 8: Loading Persistent Index
   ---------------------------------------------- */

/* Load the previously saved index from index.dat */
static void load_index(void) {

    // Open the index file
    FILE *f = fopen("index.dat", "r");

    if (f == NULL) {
        printf(" index.dat not found. Save an index first.\n");
        return;
    }

    char line[LINE_LEN];

    int version;
    int sw;
    int ndocs;

    // Read and check the file version
    if (fgets(line, sizeof line, f) == NULL) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    if (sscanf(line, "COMP1028IDX %d", &version) != 1) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    if (version != 1) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    // Read and check the stopword setting
    if (fgets(line, sizeof line, f) == NULL) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    if (sscanf(line, "STOPWORDS %d", &sw) != 1) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    // Read and check the number of documents
    if (fgets(line, sizeof line, f) == NULL) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    if (sscanf(line, "DOCS %d", &ndocs) != 1 || ndocs < 0) {
        printf(" index.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    // Clear the previous index and collection
    free_index();
    free_collection();
    clear_last_results();

    use_stopwords = sw;

    // Allocate memory for the documents
    int array_size = ndocs;

    if (array_size == 0) {
        array_size = 1;
    }

    collection.docs = calloc((size_t)array_size, sizeof(Document));

    if (collection.docs == NULL) {
        printf(" Out of memory.\n");
        fclose(f);
        return;
    }

    collection.capacity = ndocs;

    // Read the document information
    for (int i = 0; i < ndocs; i++) {

        Document *d = &collection.docs[i];

        if (fgets(line, sizeof line, f) == NULL) {
            printf(" index.dat is corrupt (document table).\n");
            free_collection();
            fclose(f);
            return;
        }

        int result = sscanf(line, "%d\t%ld\t%ld\t%255[^\t]\t%1023[^\n]",
                            &d->id, &d->total_terms, &d->unique_terms,
                            d->filename, d->path);

        if (result != 5) {
            printf(" index.dat is corrupt (document table).\n");
            free_collection();
            fclose(f);
            return;
        }

        // Check whether the document ID is correct
        if (d->id != i) {
            printf(" index.dat is corrupt (document table).\n");
            free_collection();
            fclose(f);
            return;
        }

        collection.count++;
        index.total_terms += d->total_terms;
    }

    // Get the folder name from the first document's path
    if (collection.count > 0) {

        char tmp[PATH_LEN];

        snprintf(tmp, sizeof tmp, "%s", collection.docs[0].path);

        // Find the last slash in the path
        char *slash = strrchr(tmp, '/');

        if (slash != NULL) {
            *slash = '\0';
        }

        snprintf(collection.folder, sizeof collection.folder, "%.511s", tmp);
    }

    // Read the number of unique terms
    long nterms;

    if (fgets(line, sizeof line, f) == NULL) {
        printf(" index.dat is corrupt (term header).\n");
        free_collection();
        fclose(f);
        return;
    }

    if (sscanf(line, "TERMS %ld", &nterms) != 1 || nterms < 0) {
        printf(" index.dat is corrupt (term header).\n");
        free_collection();
        fclose(f);
        return;
    }

    char word[MAX_WORD];

    // Read each term and its posting list
    for (long i = 0; i < nterms; i++) {

        int df;

        // Read the word and its document frequency
        if (fscanf(f, "%127s %d", word, &df) != 2 || df < 0) {
            printf(" index.dat is corrupt (term entry).\n");
            free_index();
            free_collection();
            fclose(f);
            return;
        }

        // Find the term or create a new one
        Term *t = find_or_create_term(word, NULL);

        if (t == NULL) {
            printf(" Out of memory.\n");
            free_index();
            free_collection();
            fclose(f);
            return;
        }

        // Read each posting for this term
        for (int j = 0; j < df; j++) {

            int doc;
            int fr;

            if (fscanf(f, " %d:%d", &doc, &fr) != 2) {
                printf(" index.dat is corrupt (posting).\n");
                free_index();
                free_collection();
                fclose(f);
                return;
            }

            // Check whether the document ID is valid
            if (doc < 0 || doc >= ndocs) {
                printf(" index.dat is corrupt (posting).\n");
                free_index();
                free_collection();
                fclose(f);
                return;
            }

            // Allocate memory for a new posting
            Posting *p = malloc(sizeof *p);

            if (p == NULL) {
                printf(" Out of memory.\n");
                free_index();
                free_collection();
                fclose(f);
                return;
            }

            // Store the posting information
            p->doc_id = doc;
            p->freq = fr;
            p->next = NULL;

            // Add the posting to the linked list
            if (t->tail == NULL) {
                t->head = p;
            }

            else {
                t->tail->next = p;
            }

            t->tail = p;

            t->doc_freq++;
            index.total_postings++;
        }
    }

    // Close the file after loading
    fclose(f);

    // Mark the index as successfully loaded
    index_built = 1;

    // Display loading results
    printf(" Loaded index: %d docs, %ld unique terms, %ld postings.\n",
           collection.count, index.unique_terms, index.total_postings);
}


/* -------------------------------------------------
        SECTION 9: View Document & Benchmarking
   ------------------------------------------------- */

/* Display the contents of a selected document */
static void view_document(void) {

    // Check whether a collection has been loaded
    if (collection.count == 0) {
        printf(" Load a collection first.\n");
        return;
    }

    // Ask the user to enter a document ID
    int id = read_int("Enter document ID: ", 0, collection.count - 1, -1);

    if (id < 0) {
        return;
    }

    // Get the selected document
    Document *d = &collection.docs[id];

    // Read the document contents
    long len = 0;

    char *text = read_file(d->path, &len);

    if (text == NULL) {
        printf(" Cannot read '%s'.\n", d->path);
        return;
    }

    // Display document information
    printf("--- %s (ID %d, %ld bytes, %ld terms, %ld unique) ---\n",
           d->filename,
           d->id,
           len,
           d->total_terms,
           d->unique_terms);

    // Check whether the document is empty
    if (len == 0) {

        printf("(empty document)\n");
    }

    else {

        // Display up to 1500 characters
        printf("%.1500s", text);

        // Show a message if the document is too long
        if (len > 1500) {
            printf("\n... [truncated]");
        }

        printf("\n");
    }

    // Free the allocated memory
    free(text);
}


/* Compare indexed search with linear search and save the results */
static void benchmark(void) {

    // Check whether the index has been built
    if (!index_built) {
        printf(" Build or load the index first.\n");
        return;
    }

    // Ask the user for a search query
    char query[LINE_LEN];

    if (!read_line("Benchmark query: ", query, sizeof query)) {
        return;
    }

    // Convert the query into searchable terms
    char terms[MAX_QUERY_TERMS][MAX_WORD];

    int n = parse_query(query, terms);

    if (n == 0) {
        printf(" Query is empty after normalization.\n");
        return;
    }

    // Ask how many times the benchmark should run
    int runs = read_int("Number of repetitions (1-1000): ",
                        1, 1000, 10);

    // Temporarily use term-frequency scoring for both searches
    int saved_mode = scoring_mode;

    scoring_mode = 1;

    int cnt_idx = 0;
    int cnt_lin = 0;

    // Measure the time taken by indexed search
    clock_t t0 = clock();

    for (int i = 0; i < runs; i++) {

        Result *r = search_index(terms, n, &cnt_idx);

        free(r);
    }

    clock_t t1 = clock();

    double t_idx = 1000.0 * (double)(t1 - t0) /
                   CLOCKS_PER_SEC / runs;

    // Measure the time taken by linear search
    t0 = clock();

    for (int i = 0; i < runs; i++) {

        Result *r = search_linear(terms, n, &cnt_lin);

        free(r);
    }

    t1 = clock();

    double t_lin = 1000.0 * (double)(t1 - t0) /
                   CLOCKS_PER_SEC / runs;

    // Restore the original scoring method
    scoring_mode = saved_mode;

    // Display benchmark results
    printf(" Query '%s' (%d term(s)), %d run(s), %d document(s)\n",
           query, n, runs, collection.count);

    printf("  Indexed search : %.4f ms/query (%d matches)\n",
           t_idx, cnt_idx);

    printf("  Linear scan    : %.4f ms/query (%d matches)\n",
           t_lin, cnt_lin);

    // Calculate the speed-up
    if (t_idx > 0.0) {

        double speed_up = t_lin / t_idx;

        printf("  Speed-up       : %.1fx\n", speed_up);
    }

    else {

        printf("  Indexed search too fast to measure; increase repetitions.\n");
    }

    // Check whether both search methods return the same number of matches
    if (cnt_idx != cnt_lin) {
        printf("  WARNING: match counts differ - check for a bug!\n");
    }

    // Open benchmark.csv in append mode
    FILE *f = fopen("benchmark.csv", "a");

    if (f != NULL) {

        // Move to the end of the file
        fseek(f, 0, SEEK_END);

        // Check whether the file is empty
        if (ftell(f) == 0) {

            // Write the CSV header
            fprintf(f, "query,terms,docs,runs,indexed_ms,linear_ms,matches_indexed,matches_linear\n");
        }

        // Save the benchmark results
        fprintf(f, "\"%s\",%d,%d,%d,%.6f,%.6f,%d,%d\n",
                query,
                n,
                collection.count,
                runs,
                t_idx,
                t_lin,
                cnt_idx,
                cnt_lin);

        // Close the CSV file
        fclose(f);

        printf("  Result appended to benchmark.csv\n");
    }
}

/* ------------------------------------------------
        SECTION 10: Settings and Configuration
   ------------------------------------------------ */

/* Display the settings menu */
static void settings(void) {

    int option;

    do {
        printf("\n====Settings====\n");
        printf("1. Change number of results shown\n");
        printf("2. Change scoring mode\n");
        printf("3. Remove / keep stopwords\n");
        printf("4. Return to main menu\n");

        option = read_int("Please enter an option (1-4): ", 1, 4, 4);

        switch (option) {

            case 1:
                change_results();
                break;

            case 2:
                change_scoring_mode();
                break;

            case 3:
                change_stopwords();
                break;

            case 4:
                printf("Returning to main menu....\n");
                break;
        }

    } while (option != 4);
}


/* Change the maximum number of search results displayed */
static void change_results(void) {

    printf("Current number of results to be shown: %d\n",
           max_search_results);

    int new_max_results = read_int(
        "Enter new number of results (1-100): ",
        1, 100, max_search_results
    );

    // Ask the user to confirm the change
    if (confirm_yes_no("Confirm? (Y/N): ")) {

        max_search_results = new_max_results;

        printf("Settings updated.\n");
    }

    else {

        printf("No changes applied.\n");
    }
}


/* Change the search scoring method */
static void change_scoring_mode(void) {

    // Display the current scoring mode and the mode it will change to
    if (scoring_mode == 1) {

        printf("Current scoring mode: Simple raw term frequency\n");

        printf("This will switch the scoring mode to: "
               "Term Frequency-Inverse Document Frequency (TF-IDF).\n");
    }

    else {

        printf("Current scoring mode: Term Frequency-Inverse Document Frequency (TF-IDF)\n");

        printf("This will switch the scoring mode to: "
               "Simple raw term frequency.\n");
    }

    // Ask the user to confirm the change
    if (confirm_yes_no("Do you confirm? (Y/N): ")) {

        if (scoring_mode == 1) {
            scoring_mode = 2;
        }

        else {
            scoring_mode = 1;
        }

        printf("Scoring mode successfully changed!\n");
    }

    else {

        printf("No changes applied.\n");
    }
}


/* Change whether stopwords are included in the index */
static void change_stopwords(void) {

    // Display the current stopword setting
    if (use_stopwords) {

        printf("Stopwords are currently: REMOVED "
               "(ignored when indexing and searching)\n");
    }

    else {

        printf("Stopwords are currently: KEPT "
               "(indexed and searchable)\n");
    }

    // Ask the user whether they want to change the setting
    if (use_stopwords) {

        if (!confirm_yes_no("Keep stopwords instead? (Y/N): ")) {

            printf("No changes applied.\n");
            return;
        }
    }

    else {

        if (!confirm_yes_no("Remove stopwords instead? (Y/N): ")) {

            printf("No changes applied.\n");
            return;
        }
    }

    // Change the stopword setting
    if (use_stopwords) {
        use_stopwords = 0;
    }

    else {
        use_stopwords = 1;
    }

    printf("Stopword setting changed.\n");

    // Check whether a collection has been loaded
    if (collection.count > 0) {

        // Ask whether the index should be rebuilt immediately
        if (confirm_yes_no(
            "The index must be rebuilt for this to take effect. Rebuild now? (Y/N): "
        )) {

            build_index();
        }

        else {

            // Mark the existing index as outdated
            index_built = 0;

            printf("Index marked out of date. "
                   "Choose 'Build index' from the main menu before searching.\n");
        }
    }
}

/* ----------------------------------------------
              SECTION 11: Menu & Main
   ---------------------------------------------- */
static void run_menu (void) {
    int choice;

    do {
        printf("\n===== MAIN MENU =====\n");
        printf("1. Search\n");
        printf("2. View document\n");
        printf("3. Load collection\n");
        printf("4. Build index\n");
        printf("5. Show statistics\n");
        printf("6. Save results/report\n");
        printf("7. Settings\n");
        printf("8. Start benchmark test\n");
        printf("9. Save index\n");
        printf("10. Load index\n");
        printf("0. Exit\n");
        printf("=====================\n");

        choice = read_int("Enter your choice: ", 0, 10, 0);     // EOF => 0 => exit

        switch (choice) {
            case 1:  do_search();       
                      break;
            case 2:  view_document();   
                      break;
            case 3:  load_collection(); 
                      break;
            case 4:  build_index();     
                      break;
            case 5:  show_statistics(); 
                      break;
            case 6:  save_report();     
                      break;
            case 7:  settings();        
                      break;
            case 8:  benchmark();       
                      break;
            case 9:  save_index();      
                      break;
            case 10: load_index();      
                      break;
            case 0:  printf("Exiting program\n"); 
                      break;
        }
    } 
              while (choice != 0);
}

int main (void) {
    run_menu();

    // Release everything before quitting
    free_index();
    free_collection();
    clear_last_results();
    return 0;
}
