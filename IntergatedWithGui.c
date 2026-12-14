/*
 * COMP1028 Group Coursework - Document Search and Information Retrieval System
 * Members: Chloe Ng Xuet Li (20911931)
          : Mohamed Radzi Bin Mohamed Saleh (20897367)
          : Sofea Mysara Binti Nasrudin (20828091)
          : Hemamalini Athiur Venugopal (20805973)
          : Mohamed Yaish Ali (20798601)

 * Sections Overview
 * 1. Constants, Structures, Globals, Prototypes
 * 2. Tokenizer & File Helpers ............... Radzi
 * 3. Inverted Index ......................... Chloe
 * 3b. Linked-List Index (Comparison Only) ... Everyone
 * 4. Memory Cleanup ......................... Sofea
 * 5. Loading and Building ................... Sofea
 * 6. Query, Ranking and Display ............. Chloe
 * 7. Statistics, Report, Saving Index........ Hema
 * 8. Loading Persistent Index ............... Hema
 * 9. View Document, Benchmark, Quality ...... Yaish
 * 9b. Hash Table vs Linked-List Comparison .. Everyone
 * 10. Settings and Configuration ............ Yaish
 * 11. Menu and Main ......................... Yaish
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>       // timing (index build, search) and report timestamp
#include <dirent.h>     // opendir/readdir: list the files in a folder
#include <sys/stat.h>   // stat/S_ISREG: check that an entry is a normal file

/* ---------------------------------------
        SECTION 1: Constants
   --------------------------------------- */
#define HASH_SIZE 50021     // Prime number: spreads words evenly over the buckets
#define MAX_WORD 128        // Longest word, including the '\0'
#define MAX_QUERY_TERMS 64  // Most words in one query (the match mask has 64 bits)
#define NAME_LEN 256        // Longest file name
#define PATH_LEN 1024       // Longest file path
#define LINE_LEN 4096       // Size of the buffer used to read one line

/* ------------------------------------
        SECTION 1: Data Structures
   ------------------------------------ */
// One entry in a word's posting list: "this word appears in document doc_id, freq times"
typedef struct Posting {
    int doc_id;
    int freq;
    struct Posting *next;
} Posting;

// One word in the index, with a linked list of the documents that contain it
typedef struct Term {
    char *word;
    int doc_freq;           // number of documents that contain the word
    Posting *head, *tail;   // first and last posting
    struct Term *next;      // next word in the same hash bucket
} Term;

// Information about one document file
typedef struct {
    int id;
    char filename[NAME_LEN];
    char path[PATH_LEN];
    long total_terms;       // words indexed in this document
    long unique_terms;      // different words in this document
} Document;

// All loaded documents
typedef struct {
    Document *docs;
    int count;
    int capacity;
    char folder[512];
} Collection;

// The inverted index: a hash table of Terms
// The hash table: an array of HASH_SIZE slots ("buckets"). Each slot holds the first word of a chain of the words whose hash number is that slot, or NULL if no word landed there.
typedef struct {
    Term *buckets[HASH_SIZE];
    long unique_terms;
    long total_postings;
    long total_terms;
} Index;

// One search result: which document, its score, and which query words it matched
typedef struct {
    int doc_id;
    double score;
    // A "bit mask": one number used as 64 on/off switches. Bit i is 1 if query word i was found in this document. 
    uint64_t mask;          // bit i is 1 if query word i was found
} Result;

typedef struct ListEntry {
     const char *word;
     const Posting *head;          // first posting of this word
     int doc_freq;                 // number of documents that contain the word
     struct ListEntry *next;       // next word in the list
} ListEntry;
/* ------------------------------------
        SECTION 1: Global Variables
   ------------------------------------ */
static Collection collection;
static Index g_index;
static int index_built = 0;     // 1 once the index is built or loaded
static int use_stopwords = 1;   // 1 = ignore stopwords
static int scoring_mode = 1;    // 1 = term frequency, 2 = TF-IDF
static int max_search_results = 10;
static int index_skipped = 0;
static int index_empty = 0;
static double index_build_time = 0.0;
static double index_memory_kb = 0.0;

// The last search, kept so it can be written to the report
static char last_query[LINE_LEN] = "";
static char last_terms[MAX_QUERY_TERMS][MAX_WORD];
static int last_nterms = 0;
static Result *last_results = NULL;
static int last_count = 0;
static int last_scoring_mode = 1;   // settings used by that search
static int last_max_results = 10;

static const char *STOPWORDS[] = {"a", "an", "the", "and", "or",
                                  "is", "am", "are", "was", "were",
                                  "i", "you", "he", "she", "it",
                                  "they", "we", "as", "at", "be",
                                  "by", "for", "from", "has", "have",
                                  "had", "in", "on", "its", "of",
                                  "that", "to", "will", "with", NULL};

/* -----------------------------------------
        SECTION 1: Function Prototypes
   ----------------------------------------- */
// Only necessary functions to prevent clutter
static void free_index(void);
static void clear_last_results(void);
static double term_score(int term_freq, int doc_freq);
static void build_index(void);
static void change_results(void);
static void change_scoring_mode(void);
static void change_stopwords(void);

/* ----------------------------------------------
        SECTION 2: Tokenizer & File Helpers
   ---------------------------------------------- */
/* Read one line from any file. Removes the newline, and throws away
   the rest of the line if it is longer than the buffer.
   Returns 1 on success, 0 at end of file. */
static int read_line_from(FILE *f, char *buf, size_t size) {

    if (fgets(buf, (int)size, f) == NULL) {
        return 0;
    }

    size_t n = strlen(buf);

    if (n > 0 && buf[n - 1] == '\n') {
        buf[n - 1] = '\0';          // Remove extra enter (\n) key
    } 
    else {
        // The line was too long: skip the rest of it
        int c;

        while ((c = fgetc(f)) != '\n' && c != EOF) {
        }
    }

    // Remove a '\r' left by Windows line endings
    n = strlen(buf);

    if (n > 0 && buf[n - 1] == '\r') {
        buf[n - 1] = '\0';
    }

    return 1;
}


/* Show a prompt, then read one line from the keyboard */
static int read_line(const char *prompt, char *buf, size_t size) {

    printf("%s", prompt);
    fflush(stdout);

    return read_line_from(stdin, buf, size);
}


/* Keep asking until the user enters a whole number from low(min) to high(max).
   If the input ends (Ctrl+D), return def. */
static int read_int(const char *prompt, int lo, int hi, int def) {

    char line[LINE_LEN];

    while (1) {

        if (!read_line(prompt, line, sizeof line)) {
            return def;
        }

        char *end;
        long value = strtol(line, &end, 10);           // Converts text into a number for error checking 

        // Allow spaces after the number
        while (*end == ' ' || *end == '\t') {
            end++;
        }

        // Valid if we read digits, nothing else follows, and it is in range
        if (end != line && *end == '\0' && value >= lo && value <= hi) {
            return (int)value;
        }

        printf("\nInvalid input. Please enter a whole number from %d to %d.\n",
               lo, hi);
    }
}


/* Ask a Yes/No question. Returns 1 for Y, 0 for N */
static int confirm_yes_no(const char *prompt) {

    char line[LINE_LEN];

    while (1) {

        if (!read_line(prompt, line, sizeof line)) {
            return 0;
        }

        // Only a single character Y/y/N/n is accepted
        if (line[0] != '\0' && line[1] == '\0') {

            if (line[0] == 'Y' || line[0] == 'y') {
                return 1;
            }

            if (line[0] == 'N' || line[0] == 'n') {
                return 0;
            }
        }

        printf("\nInvalid input. Please enter Y or N.\n");
    }
}


/* Does the file name end with ".txt" (any letter case)? */
static int has_txt_extension(const char *name) {

    size_t n = strlen(name);

    if (n < 5) {
        return 0;
    }

    const char *ext = name + n - 4;

    return ext[0] == '.' && tolower((unsigned char)ext[1]) == 't' && tolower((unsigned char)ext[2]) == 'x' && tolower((unsigned char)ext[3]) == 't';
}


/* Read a whole file into a new string. The caller must free() it.
   Returns NULL if the file cannot be read. */
static char *read_file(const char *path, long *out_len) {

    FILE *f = fopen(path, "rb");          // "rb" = read in binary mode, so the bytes are read exactly as they are stored.

    if (f == NULL) {
        return NULL;
    }

    // Find the file size by jumping to the end
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }

    long len = ftell(f);

    if (len < 0) {
        fclose(f);
        return NULL;
    }

    rewind(f);

    // Reserve memory for the whole file, including the NULL last character
    char *buf = malloc((size_t)len + 1);

    if (buf == NULL) {
        fclose(f);
        return NULL;
    }

    size_t got = fread(buf, 1, (size_t)len, f);

    if (got != (size_t)len || ferror(f)) {
    free(buf);
    fclose(f);
    return NULL;
}

    buf[got] = '\0';
    fclose(f);

    if (out_len != NULL) {
        *out_len = (long)got;
    }

    return buf;
}


/* Get the next word from the text and make it lowercase.
   A word is a run of letters/digits; everything else is a separator.
   *p moves forward so the next call continues where this one stopped.
   Returns 1 if a word was found, 0 at the end of the text. */
static int next_token(const char **p, char *out) {

    const char *s = *p;

    // Skip spaces and punctuation
    while (*s != '\0' && !isalnum((unsigned char)*s)) {
        s++;
    }

    if (*s == '\0') {
        *p = s;
        return 0;
    }

    // Copy the letters/digits, converting to lowercase
    int n = 0;

    while (*s != '\0' && isalnum((unsigned char)*s)) {

        if (n < MAX_WORD - 1) {     // very long words are cut short
            out[n] = (char)tolower((unsigned char)*s);
            n++;
        }

        s++;
    }

    // Finish the word with '\0' (NULL character) so it becomes a proper C string.
    out[n] = '\0';
    *p = s;

    return 1;
}


/* Is this word in the stopword list? */
static int is_stopword(const char *w) {

    for (int i = 0; STOPWORDS[i] != NULL; i++) {

        if (strcmp(w, STOPWORDS[i]) == 0) {
            return 1;
        }
    }

    return 0;
}


/* Warn if the collection is smaller than the coursework requires */
static void validate_collection(int total_docs, long total_words) {

    if (total_docs < 50) {
        printf("\nNote: only %d documents (minimum is 50).\n",
               total_docs);
    }

    if (total_words < 100000) {
        printf("\nNote: only %ld words (minimum is 100,000).\n",
               total_words);
    }

    if (total_docs >= 50 && total_words >= 100000) {
        printf("Collection meets the minimum size requirements.\n");
    }
}

/* ---------------------------------------
         SECTION 3: Inverted Index
   --------------------------------------- */
// The index is a hash table. Each bucket holds a linked list of Terms.
// To find a word we hash it to pick a bucket, then walk that short list.

// djb2 hash: turns a word into a bucket number from 0 to HASH_SIZE-1
static unsigned long hash_word(const char *string) {

    unsigned long hash_value = 5381;    // starting value of the djb2 algorithm

    // Multiply by 33 and add the next letter. This mixes in every letter, so different words usually end up with different numbers.
    while (*string != '\0') {
        hash_value = hash_value * 33 + (unsigned char)*string;
        string++;
    }
    // The remainder after dividing by HASH_SIZE is always between 0 and HASH_SIZE-1, so it can be used as a bucket position.
    return hash_value % HASH_SIZE;
}

// Look for a word in the index. Returns its Term, or NULL if it is not there.
static Term *find_term(const char *word) {

    // Jump straight to the right bucket (no searching through all the words), then walk that bucket's short chain.
    Term *current = g_index.buckets[hash_word(word)];

    while (current != NULL) {

        if (strcmp(current->word, word) == 0) {
            return current;
        }

        current = current->next;
    }

    return NULL;
}

// Find a word in the index, or add it if it is new.
// Returns NULL if memory runs out.
// *created is set to 1 for a new word and 0 for an existing one.
static Term *find_or_create_term(const char *word, int *created) {

    Term *term = find_term(word);

    if (term != NULL) {
        if (created != NULL) {
            *created = 0;
        }
        return term;
    }

    // The word is new: make a Term and a copy of the word
    term = calloc(1, sizeof *term);     // calloc sets all fields to 0/NULL

    if (term == NULL) {
        return NULL;
    }

    term->word = malloc(strlen(word) + 1);

    if (term->word == NULL) {
        free(term);
        return NULL;
    }
    
    // The index keeps its own copy of the word, because the original text will be freed later.
    strcpy(term->word, word);

    // Put the new Term at the front of its bucket's list
    unsigned long bucket = hash_word(word);

    // Put the new word at the FRONT of its bucket's chain. That is quick: there is no need to walk to the end of the chain.      
    term->next = g_index.buckets[bucket];
    g_index.buckets[bucket] = term;
    g_index.unique_terms++;

    if (created != NULL) {
        *created = 1;
    }

    return term;
}

// Record one occurrence of a word in a document.
// Returns -1 = out of memory, 0 = existing posting updated, 1 = new posting added.
// (Documents are indexed one after another, so a word's newest posting is always at the tail of its list.)
static int add_occurrence(Term *term, int doc_id) {

    // Same document as the last posting: just count one more
    if (term->tail != NULL && term->tail->doc_id == doc_id) {
        term->tail->freq++;
        return 0;
    }

    // First time this word appears in this document: add a posting
    // Posting holds data (doc_id, freq) and a pointer to the next node.      
    Posting *posting = malloc(sizeof *posting);

    if (posting == NULL) {
        return -1;
    }

    posting->doc_id = doc_id;
    posting->freq = 1;
    posting->next = NULL;

    if (term->tail != NULL) {
        term->tail->next = posting;     // add to the end of the list
    } 
    else {
        term->head = posting;           // the list was empty
    }

    term->tail = posting;
    term->doc_freq++;
    g_index.total_postings++;

    return 1;
}

/* ----------------------------------------------------------
        SECTION 3b: Linked-List Index (Comparison Only)
   ---------------------------------------------------------- */
// ONE long linked list holding every word. To look a word up we must walk the list from the first node until we find it, which takes about N/2 comparisons for N words.
// It exists only so that menu option 12 can measure how much faster the hash table is.
// It is built from the hash table when needed and freed straight afterwards, so it can never be out of date.

// Look for a word by walking the list from the first node. Returns the node, or NULL.
static const ListEntry *find_in_list(const ListEntry *head, const char *word) {

    for (const ListEntry *entry = head; entry != NULL; entry = entry->next) {

        if (strcmp(entry->word, word) == 0) {
            return entry;
        }
    }

    return NULL;
}

// Free every node of a linked-list index.
// The words and postings belong to the hash table, so they are NOT freed here.
static void free_list_index(ListEntry *head) {

    while (head != NULL) {
        ListEntry *next = head->next;
        free(head);
        head = next;
    }
}

// Build the linked list by visiting every word stored in the hash table.
// New nodes are added at the END, so the list follows the order of the hash buckets.
// Returns 1 on success (*out_head = first node, *out_count = number of nodes), or 0 if memory runs out (nothing is left allocated).
static int build_list_index(ListEntry **out_head, long *out_count) {

    ListEntry *head = NULL;
    ListEntry *tail = NULL;
    long count = 0;

    for (int b = 0; b < HASH_SIZE; b++) {

        for (const Term *term = g_index.buckets[b]; term != NULL; term = term->next) {

            ListEntry *entry = malloc(sizeof *entry);

            if (entry == NULL) {
                free_list_index(head);
                return 0;
            }

            entry->word = term->word;
            entry->head = term->head;
            entry->doc_freq = term->doc_freq;
            entry->next = NULL;

            if (tail == NULL) {
                head = entry;           // first node
            }
            else {
                tail->next = entry;     // add after the last node
            }

            tail = entry;
            count++;
        }
    }

    *out_head = head;
    *out_count = count;

    return 1;
}

/* ---------------------------------------
        SECTION 4: Memory & Cleanup
   --------------------------------------- */

// Free every Term and Posting in an index and make it empty.
// Safe to call twice: the second call has nothing left to free.
static void free_index_struct(Index *ix) {

    for (int b = 0; b < HASH_SIZE; b++) {

        Term *term = ix->buckets[b];

        while (term != NULL) {

            // Free the posting list of this word
            Posting *posting = term->head;

            while (posting != NULL) {
                // Remember the next node BEFORE freeing this one.      
                Posting *next_posting = posting->next;
                free(posting);          // Memory must not be touched after free()
                posting = next_posting;
            }

            // Free the word and the Term itself
            Term *next_term = term->next;

            free(term->word);
            free(term);
            term = next_term;
        }

        ix->buckets[b] = NULL;
    }

    ix->unique_terms = 0;
    ix->total_postings = 0;
    ix->total_terms = 0;
}

// Free the global index and mark it as "not built"
static void free_index(void) {

    free_index_struct(&g_index);
    index_built = 0;
}

// Forget the results of the last search
static void clear_last_results(void) {

    free(last_results);

    last_results = NULL;
    last_count = 0;
    last_nterms = 0;
    last_query[0] = '\0';
}

// Free the documents, the index and the last results
static void free_collection(void) {

    free_index();
    clear_last_results();

    free(collection.docs);

    collection.docs = NULL;
    collection.count = 0;
    collection.capacity = 0;
    collection.folder[0] = '\0';
}

/* ------------------------------------------
        SECTION 5: Loading & Building
   ------------------------------------------ */

// Compare two file names so that numbers sort naturally (doc2 before doc10).
// Used by qsort.
static int cmp_docs_by_name(const void *a, const void *b) {

    const char *x = ((const Document *)a)->filename;
    const char *y = ((const Document *)b)->filename;

    const char *s = x;
    const char *t = y;

    while (*s != '\0' && *t != '\0') {

        if (isdigit((unsigned char)*s) && isdigit((unsigned char)*t)) {

            // Both are at a number: skip leading zeros, then compare the numbers
            while (*s == '0') {
                s++;
            }

            while (*t == '0') {
                t++;
            }

            const char *s_start = s;
            const char *t_start = t;

            while (isdigit((unsigned char)*s)) {
                s++;
            }

            while (isdigit((unsigned char)*t)) {
                t++;
            }

            int len_s = (int)(s - s_start);
            int len_t = (int)(t - t_start);

            // The number with more digits is bigger
            if (len_s != len_t) {
                return (len_s < len_t) ? -1 : 1;
            }

            // Same number of digits: compare digit by digit
            int result = strncmp(s_start, t_start, (size_t)len_s);

            if (result != 0) {
                return result;
            }

        } 
        else {

            // Ordinary characters: compare them directly
            if ((unsigned char)*s != (unsigned char)*t) {
                return ((unsigned char)*s < (unsigned char)*t) ? -1 : 1;
            }

            s++;
            t++;
        }
    }

    // One name ended first: the shorter one comes first
    if (*s == '\0' && *t != '\0') {
        return -1;
    }

    if (*s != '\0' && *t == '\0') {
        return 1;
    }

    return strcmp(x, y);
}


/* Remove trailing spaces and slashes from a folder path */
static void clean_folder_path(char *folder) {

    size_t len = strlen(folder);

    while (len > 0 && isspace((unsigned char)folder[len - 1])) {
        folder[len - 1] = '\0';
        len--;
    }

    while (len > 1 && (folder[len - 1] == '/' || folder[len - 1] == '\\')) {
        if (len == 3 &&
        isalpha((unsigned char)folder[0]) &&
        folder[1] == ':') {
        break;
    }
        folder[len - 1] = '\0';
        len--;
    }
}


// Make the docs array bigger when it is full. Returns 1 on success, 0 if out of memory. 
static int grow_docs(Document **docs, int *capacity) {

    int current_capacity = *capacity;
    int new_capacity;

    if (current_capacity == 0) {
          new_capacity = 64;
    }
    else {
          new_capacity = current_capacity * 2;
    }

    Document *bigger = realloc(*docs, (size_t)new_capacity * sizeof **docs);

    if (bigger == NULL) {
        return 0;
    }

    *docs = bigger;
    *capacity = new_capacity;

    return 1;
}
/* Recursively collect .txt files from a folder and all its subfolders. The filename stored for each document trees from exhausting the stack. */
static int find_txt_files_recursive(const char *root, const char *current, const char *relative, Document **docs, int *count, int *capacity, int *skip_long, int depth){
          // Prevent exceessively deep directory trees from exhausting the stack.
          if (depth > 64){
              return 1;
          }
        DIR *dir = opendir(current);
          if(dir == NULL){
                    return 1;
          }
          struct dirent *entry;
          while ((entry = readdir(dir)) != NULL){
                    if(strcmp(entry->d_name, ".") ==0 || strcmp(entry->d_name, "..") == 0) {
                              continue;
                    }
                    char child_path[PATH_LEN];
                    char child_relative[PATH_LEN];

                    int path_len = snprintf(child_path, sizeof child_path, "%s/%s", current, entry->d_name);
                    int rel_len;

                    if(relative[0] == '\0'){
                              rel_len = snprintf(child_relative, sizeof child_relative, "%s", entry->d_name);
                    }else {
                          rel_len = snprintf(child_relative, sizeof child_relative, "%s/%s", relative, entry->d_name);    
                    }
                    if (path_len < 0 || path_len >= (int)sizeof child_path || rel_len < 0 || rel_len >= (int)sizeof child_relative){
                              (*skip_long)++;
                              continue;
                    }

                    struct stat st;
                    if (stat(child_path, &st) != 0) {
                              continue;
                    }

                    if (S_ISDIR(st.st_mode)){
                              if(!find_txt_files_recursive(root, child_path, child_relative, docs, count, capacity, skip_long, depth + 1)) {
                                        closedir(dir);
                                        return 0;
                              }
                              continue;
                    }
                    if (!S_ISREG(st.st_mode) || !has_txt_extension(entry->d_name)){
                              continue;
                    }

                    if(strlen(child_relative) >= NAME_LEN){
                              (*skip_long)++;
                              continue;
                    }

                    if(*count >= *capacity && !grow_docs(docs, capacity)){
                              printf("Out of memory.\n");
                              closedir(dir);
                              return 0;
                    }

                    Document *doc = &(*docs)[*count];
                    memset(doc, 0, sizeof *doc);

                    snprintf(doc->filename, sizeof doc->filename, "%s", child_relative);
                    snprintf(doc->path, sizeof doc->path, "%s", child_path);
                    (*count)++;
          }
          closedir(dir);
          (void)root;
          return 1;
}

/* List all .txt files under folder, including nested subfolders. Returns 1 on success, 0 if memory allocation fails. The caller must free(*out_docs). */
static int find_txt_files(const char *folder, Document **out_docs, int *out_count) {

    DIR *dir = opendir(folder);

    if (dir == NULL) {
        printf("Cannot open folder '%s'.\n", folder);
        return 0;
    }

    Document *docs = NULL;
    int count = 0;
    int capacity = 0;
    int skip_long = 0;

    if (!find_txt_files_recursive(folder, folder, "", &docs, &count, &capacity, &skip_long, 0)) {
              free(docs);
              return 0;
    }

    if (skip_long > 0) {
        printf("Warning: %d file(s) skipped because the name is too long.\n", skip_long);
    }

    *out_docs = docs;
    *out_count = count;

    return 1;
}

// Loads documents from a folder selected by the user.
// Returns the number of documents loaded, or 0 if loading fails.
static int load_collection_from_folder(const char *folder_path){

char folder[512];
snprintf(folder, sizeof folder, "%s", folder_path);

clean_folder_path(folder);

if (folder[0] == '\0') {
          return 0;
}

Document *docs = NULL;
int count = 0;
if(!find_txt_files(folder, &docs, &count)){
          return 0;
}

if (count == 0) {
          free(docs);
          return 0;
}

qsort(docs, (size_t)count, sizeof *docs, cmp_docs_by_name);

for (int i = 0; i < count; i++){
          docs[i].id = i;
}

free_collection();

collection.docs = docs;
collection.count = count; 
collection.capacity = count;

snprintf(collection.folder, sizeof collection.folder, "%s", folder);

return count;
}

/* Ask for a folder and load its .txt files.
   If loading fails, the previous collection is kept. */
static void load_collection(void) {

    char folder[512];

    if (!read_line("\nEnter folder path containing .txt files: ", folder, sizeof folder)) {
        return;
    }

    clean_folder_path(folder);

    if (folder[0] == '\0') {
        printf("Folder path cannot be empty.\n");
        return;
    }

    Document *docs = NULL;
    int count = 0;

    if (!find_txt_files(folder, &docs, &count)) {

        if (collection.count > 0) {
            printf("Previous collection kept.\n");
        }

        return;
    }

    if (count == 0) {

        printf("No .txt files found in '%s'.\n", folder);

        if (collection.count > 0) {
            printf("Previous collection kept.\n");
        }

        free(docs);
        return;
    }

    // Sort by name, then give each document its ID (its position in the array)
    // qsort calls cmp_docs_by_name to decide which of two documents comes first.      
    qsort(docs, (size_t)count, sizeof *docs, cmp_docs_by_name);

    for (int i = 0; i < count; i++) {
        docs[i].id = i;
    }

    // Everything worked: replace the old collection (this also frees the old index)
    free_collection();

    collection.docs = docs;
    collection.count = count;
    collection.capacity = count;
    snprintf(collection.folder, sizeof collection.folder, "%s", folder);

    printf("Found %d .txt document(s) in '%s'.\n", count, folder);
    printf("\nNow choose 'Build Index'.\n");
}


/* Add all the words of one document to the index.
   Returns 1 = OK, 0 = out of memory, -1 = file could not be read. */
static int index_document(Document *doc, long *raw_words, size_t *word_bytes) {

    doc->total_terms = 0;
    doc->unique_terms = 0;

    char *text = read_file(doc->path, NULL);

    if (text == NULL) {
        return -1;
    }

    const char *position = text;
    char word[MAX_WORD];

    while (next_token(&position, word)) {

        (*raw_words)++;

        // Skip stopwords
        if (use_stopwords && is_stopword(word)) {
            continue;
        }

        int created = 0;
        // Find this word's entry in the index (it is created the first time the word is seen).      
        Term *term = find_or_create_term(word, &created);
        int result = -1;

        // Record "this word appears in this document": either add 1 to the existing count or create a new posting.      
        if (term != NULL) {
            result = add_occurrence(term, doc->id);
        }

        if (result < 0) {
            free(text);
            return 0;
        }

        if (created) {
            *word_bytes += strlen(word) + 1;    // for the memory estimate
        }

        if (result == 1) {
            doc->unique_terms++;    // first time this word is seen in this document
        }

        doc->total_terms++;
        g_index.total_terms++;
    }

    free(text);

    return 1;
}


/* Build the index from the loaded documents */
static void build_index(void) {

    if (collection.count == 0) {
        printf("\nLoad a collection first.\n");
        return;
    }

    // Start from an empty index
    free_index();
    clear_last_results();

    clock_t start = clock();

    index_skipped = 0;
    index_empty = 0;
    long raw_words = 0;         // all words, including stopwords
    size_t word_bytes = 0;      // memory used to store the words themselves

    for (int i = 0; i < collection.count; i++) {

        Document *doc = &collection.docs[i];

        int result = index_document(doc, &raw_words, &word_bytes);

        if (result == 0) {
            printf("Out of memory while indexing '%s'. Index discarded.\n", doc->filename);
            free_index();
            return;
        }

        if (result < 0) {
            printf("Warning: cannot read '%s' - skipped.\n", doc->filename);
           index_skipped++;
        } 
        else if (doc->total_terms == 0) {
            printf("Warning: '%s' is empty (no indexable terms).\n", doc->filename);
            index_empty++;
        }
    }

    // The index is ready: from now on searching is allowed.      
    index_built = 1;

    index_build_time = (double)(clock() - start) / CLOCKS_PER_SEC;

    // Rough memory estimate: bucket array + Terms + words + Postings
    index_memory_kb = ((double)sizeof g_index.buckets + (double)g_index.unique_terms * sizeof(Term) + (double)word_bytes + (double)g_index.total_postings * sizeof(Posting)) / 1024.0;

    printf("\nIndex built in %.4f s\n", index_build_time);
    printf("\nDocuments    : %d (%d skipped, %d empty)\n", collection.count, index_skipped, index_empty);
    printf("Total terms  : %ld\n", g_index.total_terms);
    printf("Unique terms : %ld\n", g_index.unique_terms);
    printf("Postings     : %ld\n", g_index.total_postings);
    printf("Memory used  : %.2f KB\n", index_memory_kb);
    validate_collection(collection.count, raw_words);
}

/* Count the documents whose file cannot be opened at its saved path.
   Used after loading an index and before benchmarking: the index search does not need the original files, but "View document" and the linear scan do. */
static int count_unreadable_docs(void) {

    int unreadable = 0;

    for (int i = 0; i < collection.count; i++) {

        FILE *f = fopen(collection.docs[i].path, "rb");

        if (f == NULL) {
            unreadable++;
        }
        else {
            fclose(f);
        }
    }

    return unreadable;
}

/* ----------------------------------------------
         SECTION 6: Query, Ranking & Display
   ---------------------------------------------- */

// Is this word already in the terms array?
static bool is_duplicate(const char *word, char terms[][MAX_WORD], int count) {

    for (int i = 0; i < count; i++) {

        if (strcmp(terms[i], word) == 0) {
            return true;
        }
    }

    return false;
}

// Make one score and one match mask for every document (all start at 0).
// Returns 1 on success, 0 if out of memory.
static int alloc_track_arrays(double **scores, uint64_t **masks) {

    *scores = NULL;
    *masks = NULL;

    if (collection.count <= 0) {
        return 1;
    }

    // calloc gives memory that is already filled with zeros, so every score starts at 0 and every mask starts with no bits set.      
    *scores = calloc((size_t)collection.count, sizeof(**scores));
    *masks = calloc((size_t)collection.count, sizeof(**masks));

    if (*scores == NULL || *masks == NULL) {
        free(*scores);
        free(*masks);
        *scores = NULL;
        *masks = NULL;
        return 0;
    }

    return 1;
}

// Used by the linear scan: count the query words in one document's text and add their scores to that document.
static void score_document_text(const char *text, int doc_id, char terms[][MAX_WORD], int nterms, double *scores, uint64_t *masks) {

    int frequencies[MAX_QUERY_TERMS] = {0};
    const char *position = text;
    char word[MAX_WORD];

    // Count how many times each query word appears
    while (next_token(&position, word)) {

        for (int i = 0; i < nterms; i++) {

            if (strcmp(word, terms[i]) == 0) {
                frequencies[i]++;
            }
        }
    }

    // Turn the counts into scores
    for (int i = 0; i < nterms; i++) {

        if (frequencies[i] == 0) {
            continue;
        }

        Term *term = find_term(terms[i]);   // only needed for doc_freq (TF-IDF)

        if (term != NULL) {
            scores[doc_id] += term_score(frequencies[i], term->doc_freq);
            masks[doc_id] |= (UINT64_C(1) << i);
        }
    }
}

// Turn the query text into a list of unique, lowercase search words.
// Returns how many words were found.
static int parse_query(const char *query, char terms[][MAX_WORD]) {

    int count = 0;
    const char *position = query;
    char word[MAX_WORD];

    while (next_token(&position, word)) {

        if (use_stopwords && is_stopword(word)) {
            continue;
        }

        if (count >= MAX_QUERY_TERMS) {
            break;
        }

        if (is_duplicate(word, terms, count)) {
            continue;
        }

        strcpy(terms[count], word);
        count++;
    }

    return count;
}

// Sort order for results: highest score first; if equal, lowest document ID first
static int cmp_result(const void *a, const void *b) {

    const Result *first = (const Result *)a;
    const Result *second = (const Result *)b;

    /* qsort calls this function with two results. A NEGATIVE return value puts 'first' earlier,
       a POSITIVE value puts it later. Returning -1 when 'first' has the higher score therefore
       puts the highest scores at the front. */
          
    if (first->score > second->score) {
        return -1;
    }

    if (first->score < second->score) {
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

// Score of ONE query word in ONE document.
// Mode 1 (term frequency): score = tf
// Mode 2 (TF-IDF): score = (1 + ln(tf)) * ln(1 + N / df)
// where tf = times the word appears in the document,
// df = number of documents containing the word, N = number of documents
static double term_score(int term_freq, int doc_freq) {

    if (doc_freq <= 0 || collection.count <= 0) {
        return 0.0;
    }

    if (scoring_mode == 2) {
        // tf_part grows slowly (10 occurrences are not worth 10 times one occurrence).
        // idf_part is larger for words that appear in FEW documents, because they say more.
        double tf_part = 1.0 + log((double)term_freq);
        double idf_part = log(1.0 + (double)collection.count / (double)doc_freq);
        return tf_part * idf_part;
    }

    return (double)term_freq;
}

// Collect the documents that matched at least one word into a sorted array.
// *count = number of matches (or -1 if out of memory).
static Result *finalise_results(double *scores, uint64_t *masks, int *count) {

    // A document matched if its mask is not 0
    int matched = 0;

    for (int i = 0; i < collection.count; i++) {

        if (masks[i] != 0) {
            matched++;
        }
    }

    *count = matched;

    if (matched == 0) {
        return NULL;
    }

    Result *results = malloc((size_t)matched * sizeof(*results));

    if (results == NULL) {
        *count = -1;
        return NULL;
    }

    int next = 0;

    for (int i = 0; i < collection.count; i++) {

        if (masks[i] != 0) {
            results[next].doc_id = i;
            results[next].score = scores[i];
            results[next].mask = masks[i];
            next++;
        }
    }

    // Sort the matches, best score first (cmp_result decides the order).      
    qsort(results, (size_t)matched, sizeof(*results), cmp_result);

    return results;
}

/* Shared search routine used by both index types.
   Each query word is looked up either in the hash table (use_list = 0) or in the linked-list index 'list' (use_list = 1). 
   Everything after the lookup (scoring, the match mask, sorting) is exactly the same, so the two can be compared fairly.
   Only the posting lists of the query words are visited, so documents without those words are never touched. */
static Result *search_postings(int use_list, const ListEntry *list, char terms[][MAX_WORD], int nterms, int *count) {

    double *scores = NULL;
    uint64_t *masks = NULL;

    if (!alloc_track_arrays(&scores, &masks)) {
        *count = -1;
        return NULL;
    }

    for (int i = 0; i < nterms; i++) {

        // Look the word up; we only need its posting list and its document frequency
        const Posting *head = NULL;
        int doc_freq = 0;

        if (use_list) {
            const ListEntry *entry = find_in_list(list, terms[i]);

            if (entry != NULL) {
                head = entry->head;
                doc_freq = entry->doc_freq;
            }
        }
        else {
            const Term *term = find_term(terms[i]);

            if (term != NULL) {
                head = term->head;
                doc_freq = term->doc_freq;
            }
        }

        if (head == NULL) {
            continue;       // this word is not in any document
        }

        // Walk the posting list: one entry per document containing the word
        for (const Posting *p = head; p != NULL; p = p->next) {

            if (p->doc_id < 0 || p->doc_id >= collection.count) {
                continue;
            }

            // Add this word's score to the document it was found in.
            scores[p->doc_id] += term_score(p->freq, doc_freq);
            // Switch on bit i of this document's mask. '1 << i' makes a number with only bit i on, and '|=' turns it on without changing the other bits.
            masks[p->doc_id] |= (UINT64_C(1) << i);
        }
    }

    Result *results = finalise_results(scores, masks, count);

    free(scores);
    free(masks);

    return results;
}

// Search using the inverted index: only the posting lists of the query words are visited, so documents without those words are never touched.
static Result *search_index(char terms[][MAX_WORD], int nterms, int *count) {

    return search_postings(0, NULL, terms, nterms, count);
}

// Search using the linked-list index (only for the comparison in menu option 12)
static Result *search_list_index(const ListEntry *list, char terms[][MAX_WORD], int nterms, int *count) {

    return search_postings(1, list, terms, nterms, count);
}

// Search WITHOUT the index (only used to benchmark against search_index): every document is read from disk and split into words for every query.
static Result *search_linear(char terms[][MAX_WORD], int nterms, int *count) {

    double *scores = NULL;
    uint64_t *masks = NULL;

    if (!alloc_track_arrays(&scores, &masks)) {
        *count = -1;
        return NULL;
    }

    for (int doc_id = 0; doc_id < collection.count; doc_id++) {

        char *text = read_file(collection.docs[doc_id].path, NULL);

        if (text == NULL) {
            continue;
        }

        score_document_text(text, doc_id, terms, nterms, scores, masks);
        free(text);
    }

    Result *results = finalise_results(scores, masks, count);

    free(scores);
    free(masks);

    return results;
}

// Print the query words a document matched, e.g. "foul, play"
static void print_matched_terms(FILE *out, char terms[][MAX_WORD], int nterms, uint64_t mask) {

    int first = 1;

    for (int i = 0; i < nterms; i++) {

        // Bit i of the mask is 1 if query word i matched
        if (mask & (UINT64_C(1) << i)) {

            if (!first) {
                fprintf(out, ", ");
            }

            fprintf(out, "%s", terms[i]);
            first = 0;
        }
    }
}

// Print the results as a table (to the screen or to a report file)
static void print_results(FILE *out, char terms[][MAX_WORD], int nterms, Result *results, int count, int max_show) {

    // No documents match     
    if (count <= 0) {
        fprintf(out, "No documents matched your query.\n");
        return;
    }

    // Determine how many results to display (capped at max_show)      
    int num_to_show = count;
    if (count > max_show) {
        num_to_show = max_show;
    }

    fprintf(out, "%d matching document(s). \nShowing top %d:\n\n", count, num_to_show);
    fprintf(out, "%-5s %-30s %-10s %s\n", "Rank", "File", "Score", "Matched terms");
    fprintf(out, "-----------------------------------------------------------------------------------------------------\n");

    for (int rank = 0; rank < num_to_show; rank++) {

        Result result = results[rank];
        const char *filename = collection.docs[result.doc_id].filename;

        fprintf(out, "%-5d %-30.30s %-10.2f ", rank + 1, filename, result.score);
        print_matched_terms(out, terms, nterms, result.mask);
        fprintf(out, "\n");
    }
}

// Ask for a query, search, show the results, and remember them for the report
static void do_search(void) {

    if (!index_built) {
        printf("Build or load the index first.\n");
        return;
    }

    char raw_query[LINE_LEN];

    if (!read_line("Enter search query: ", raw_query, sizeof raw_query)) {
        return;
    }

    // Split the query into lowercase words (same rules as for the documents)
    char query_terms[MAX_QUERY_TERMS][MAX_WORD];
    int term_count = parse_query(raw_query, query_terms);

    if (term_count == 0) {
        printf("Query is empty (or contains only stopwords/punctuation).\n");
        return;
    }

    printf("\nNormalised query terms: ");

    for (int i = 0; i < term_count; i++) {
        printf(" %s", query_terms[i]);
    }

    printf("\n");

    // Run the search and time it
    int result_count = 0;

    clock_t start = clock();
    Result *results = search_index(query_terms, term_count, &result_count);
    clock_t end = clock();

    if (result_count < 0) {
        printf("Error: Memory allocation failed.\n");
        return;
    }

    double elapsed_ms = 1000.0 * (double)(end - start) / CLOCKS_PER_SEC;

    print_results(stdout, query_terms, term_count, results, result_count, max_search_results);
    printf("\nSearch time: %.4f ms\n", elapsed_ms);

    // Replace the previous results with this search (done last, so an invalid query does not erase the old results)
    clear_last_results();

    last_results = results;
    last_count = result_count;
    last_nterms = term_count;
    last_scoring_mode = scoring_mode;
    last_max_results = max_search_results;

    for (int i = 0; i < term_count; i++) {
        strcpy(last_terms[i], query_terms[i]);
    }

    snprintf(last_query, sizeof last_query, "%s", raw_query);
}

/* -----------------------------------------------------
        SECTION 7: Statistics, Report, Saving Index
   ----------------------------------------------------- */

/* Write the index numbers (terms, postings) */
static void write_index_stats(FILE *out) {

    if (!index_built) {
        fprintf(out, "Index not built yet.\n");
        return;
    }

    fprintf(out, "Total terms: %ld\n", g_index.total_terms);
    fprintf(out, "Unique terms: %ld\n", g_index.unique_terms);
    fprintf(out, "Posting entries: %ld\n", g_index.total_postings);

    if (g_index.unique_terms > 0) {
        fprintf(out, "Average postings per term: %.2f\n", (double)g_index.total_postings / (double)g_index.unique_terms);
    }
}

/* Write a table with one row per document (all of them, or only the first 20) */
static void write_doc_table(FILE *out, int all_docs) {

    fprintf(out, "\n%-5s %-30s %-12s %s\n", "ID", "File", "Total terms", "Unique terms");
    fprintf(out, "-----------------------------------------------------------------------------------------------------\n");

    int limit = collection.count;

    if (!all_docs && limit > 20) {
        limit = 20;
    }

    for (int i = 0; i < limit; i++) {

        fprintf(out, "%-5d %-30.30s %-12ld %ld\n", collection.docs[i].id, collection.docs[i].filename, collection.docs[i].total_terms, collection.docs[i].unique_terms);
    }

    if (limit < collection.count) {
        fprintf(out, "...(%d more; full list is in the saved report)\n", collection.count - limit);
    }
}

/* Write averages over the whole collection (needs the index to be built) */
static void write_collection_analysis(FILE *out) {

    fprintf(out, "\n=== Collection analysis ===\n");

    long total_terms = 0;
    long total_unique = 0;
    int largest = 0;

    for (int i = 0; i < collection.count; i++) {

        total_terms += collection.docs[i].total_terms;
        total_unique += collection.docs[i].unique_terms;

        if (collection.docs[i].total_terms > collection.docs[largest].total_terms) {
            largest = i;
        }
    }

    if (total_terms == 0) {
        fprintf(out, "Largest document: all documents are empty.\n");
    } 
    else {
        fprintf(out, "Largest document: %s (%ld terms)\n", collection.docs[largest].filename, collection.docs[largest].total_terms);
    }

    fprintf(out, "Average terms per document: %.2f\n", (double)total_terms / collection.count);
    fprintf(out, "Average unique terms per document: %.2f\n", (double)total_unique / collection.count);

    if (total_terms > 0) {
        fprintf(out, "Vocabulary density: %.2f%%\n", 100.0 * (double)total_unique / (double)total_terms);
    }
}

/* Write all statistics to the screen or to a file */
static void write_stats(FILE *out, int all_docs) {

    fprintf(out, "\n=== Collection statistics ===\n");
    fprintf(out, "Folder: %s\n", collection.folder);
    fprintf(out, "Documents: %d\n", collection.count);
    fprintf(out, "Stopwords: %s\n", use_stopwords ? "removed" : "kept");

    write_index_stats(out);
    write_doc_table(out, all_docs);

    if (index_built && collection.count > 0) {
        write_collection_analysis(out);
    }
}

/* Show the statistics on the screen (first 20 documents only) */
static void show_statistics(void) {

    if (collection.count == 0) {
        printf("\nLoad a collection first.\n");
        return;
    }

    write_stats(stdout, 0);
}

/* Save the statistics and the last search to report.txt */
static void save_report(void) {

    if (collection.count == 0) {
        printf("\nLoad a collection first.\n");
        return;
    }

    FILE *f = fopen("report.txt", "w");

    if (f == NULL) {
        printf("Cannot write report.txt.\n");
        return;
    }

    time_t now = time(NULL);

    fprintf(f, "COMP1028 Search Engine Report\n");
    fprintf(f, "Generated: %s\n", ctime(&now));     // ctime() already ends with a newline

    write_stats(f, 1);

    fprintf(f, "\n=== Last search ===\n");

    if (last_query[0] == '\0') {

        fprintf(f, "(no search performed yet)\n");

    } 
    else {

        fprintf(f, "Query: %s\n", last_query);
        fprintf(f, "Scoring: %s\n", last_scoring_mode == 2 ? "TF-IDF" : "term frequency");

        print_results(f, last_terms, last_nterms, last_results, last_count, last_max_results);
    }

    if (ferror(f)) {
        printf("An error occurred while writing the report.\n");
        fclose(f);
        return;
    }

    if (fclose(f) != 0) {
        printf("Warning: report may not have been saved completely.\n");
        return;
    }

    printf("\nSaved to report.txt\n");
}

/* Save the index to index.dat
   File format (plain text):
   COMP1028IDX 1
   STOPWORDS <0|1>
   DOCS <n>
   <id> <total_terms> <unique_terms> <filename> <path>     (n lines, tab separated)
   TERMS <m>
   <word> <doc_freq> <doc_id>:<freq> <doc_id>:<freq> ...   (m lines)
*/
static void save_index(void) {

    if (!index_built) {
        printf("\nNothing to save: Build the index first.\n");
        return;
    }

    FILE *f = fopen("index.dat", "w");

    if (f == NULL) {
        printf("Cannot write index.dat.\n");
        return;
    }

    // Header
    fprintf(f, "COMP1028IDX 1\n");
    fprintf(f, "STOPWORDS %d\n", use_stopwords);
    fprintf(f, "DOCS %d\n", collection.count);

    // One line per document
    for (int i = 0; i < collection.count; i++) {

        fprintf(f, "%d\t%ld\t%ld\t%s\t%s\n", collection.docs[i].id, collection.docs[i].total_terms, collection.docs[i].unique_terms, collection.docs[i].filename, collection.docs[i].path);
    }

    // One line per word, followed by its postings
    fprintf(f, "TERMS %ld\n", g_index.unique_terms);

    for (int b = 0; b < HASH_SIZE; b++) {

        for (Term *term = g_index.buckets[b]; term != NULL; term = term->next) {

            fprintf(f, "%s %d", term->word, term->doc_freq);

            for (Posting *p = term->head; p != NULL; p = p->next) {
                fprintf(f, " %d:%d", p->doc_id, p->freq);
            }

            fprintf(f, "\n");
        }
    }

    if (ferror(f)) {
        printf("An error occurred while saving the index.\n");
        fclose(f);
        return;
    }

    if (fclose(f) != 0) {
        printf("Warning: index may not have been saved completely.\n");
        return;
    }

    printf("\nIndex saved to index.dat\n");
}

/* ----------------------------------------------
        SECTION 8: Loading Persistent Index
   ---------------------------------------------- */

/* A copy of the current data, so a failed load can be undone */
typedef struct {
    Collection coll;
    Index *idx;         // a pointer, because Index is big
    int stopwords;
    int built;
} SavedState;

/* Read the first three lines of index.dat.
   Returns 1 if they are valid, 0 otherwise. */
static int read_index_header(FILE *f, int *stopwords, int *ndocs) {

    char line[LINE_LEN];
    int version = 0;

    if (fgets(line, sizeof line, f) == NULL ||
        sscanf(line, "COMP1028IDX %d", &version) != 1 || version != 1) {
        return 0;
    }

    if (fgets(line, sizeof line, f) == NULL ||
        sscanf(line, "STOPWORDS %d", stopwords) != 1 ||
        (*stopwords != 0 && *stopwords != 1)) {
        return 0;
    }

    if (fgets(line, sizeof line, f) == NULL ||
        sscanf(line, "DOCS %d", ndocs) != 1 || *ndocs < 0) {
        return 0;
    }

    return 1;
}

/* Read the document table into collection.docs.
   Returns 1 on success, 0 on failure (a message is printed). */
static int read_document_table(FILE *f, int ndocs) {

    char line[LINE_LEN];

    collection.docs = calloc((ndocs == 0) ? 1 : (size_t)ndocs, sizeof(Document));

    if (collection.docs == NULL) {
        printf("Out of memory.\n");
        return 0;
    }

    collection.capacity = ndocs;

    for (int i = 0; i < ndocs; i++) {

        Document *d = &collection.docs[i];

        // Each line must have 5 fields, and the ID must be i
        // sscanf reads values out of a line of text: next TAB (so file names containing spaces work)
        // Returns number of values met
        if (fgets(line, sizeof line, f) == NULL || sscanf(line, "%d\t%ld\t%ld\t%255[^\t]\t%1023[^\n]", &d->id, &d->total_terms, &d->unique_terms, d->filename, d->path) != 5 || d->id != i) {

            printf("\nindex.dat is corrupt (document table).\n");
            return 0;
        }

        collection.count++;
        g_index.total_terms += d->total_terms;
    }

    // The folder is the first document's path without the file name
    if (collection.count > 0) {

        char folder[PATH_LEN];

        snprintf(folder, sizeof folder, "%s", collection.docs[0].path);

        char *slash = strrchr(folder, '/');

        if (slash != NULL) {
            *slash = '\0';
        }

        snprintf(collection.folder, sizeof collection.folder, "%.511s", folder);
    }

    return 1;
}

/* Read one word and its postings, and add them to the index.
   Returns 1 on success, 0 on failure (a message is printed). */
static int read_one_term(FILE *f, int ndocs) {

    char word[MAX_WORD];
    int doc_freq = 0;

    // fscanf returns how many values it read (read at most 127 characters, so no overflow)
    if (fscanf(f, "%127s %d", word, &doc_freq) != 2 || doc_freq < 1 || doc_freq > ndocs) {
        printf("index.dat is corrupt (term entry).\n");
        return 0;
    }

    int created = 0;
    Term *term = find_or_create_term(word, &created);

    if (term == NULL) {
        printf("Out of memory.\n");
        return 0;
    }

    if (!created) {
        printf("index.dat is corrupt (duplicate term).\n");
        return 0;
    }

    int previous_doc = -1;

    for (int j = 0; j < doc_freq; j++) {

        int doc = 0;
        int freq = 0;

        // Document IDs must be valid and increasing; freq must be at least 1
        if (fscanf(f, " %d:%d", &doc, &freq) != 2 || doc < 0 || doc >= ndocs || doc <= previous_doc || freq < 1) {

            printf("index.dat is corrupt (posting).\n");
            return 0;
        }

        previous_doc = doc;

        Posting *posting = malloc(sizeof *posting);

        if (posting == NULL) {
            printf("Out of memory.\n");
            return 0;
        }

        posting->doc_id = doc;
        posting->freq = freq;
        posting->next = NULL;

        // Add to the end of the word's posting list
        if (term->tail == NULL) {
            term->head = posting;
        }
        else {
            term->tail->next = posting;
        }

        term->tail = posting;
        term->doc_freq++;
        g_index.total_postings++;

    }

    return 1;
}


/* Read everything after the header: document table, then all terms.
   Returns 1 on success, 0 on failure. */
static int read_index_body(FILE *f, int ndocs) {

    char line[LINE_LEN];
    long nterms = 0;
    long actual_terms = 0;
    char extra;

    if (!read_document_table(f, ndocs)) {
        return 0;
    }

    /* Check that document statistics are valid. */
    for (int i = 0; i < collection.count; i++) {

        if (collection.docs[i].total_terms < 0 || collection.docs[i].unique_terms < 0 || collection.docs[i].unique_terms > collection.docs[i].total_terms) {

            printf("\nindex.dat is corrupt (document statistics).\n");
            return 0;
        }
    }

    /* Read the TERMS header. */
    if (fgets(line, sizeof line, f) == NULL || sscanf(line, "TERMS %ld %c", &nterms, &extra) != 1 || nterms < 0) {

        printf("\nindex.dat is corrupt (term header).\n");
        return 0;
    }

    /* Read the expected number of terms. */
    for (long i = 0; i < nterms; i++) {

        if (!read_one_term(f, ndocs)) {
            return 0;
        }
    }

    actual_terms = g_index.unique_terms;

    if (actual_terms != nterms) {
        printf("\nindex.dat is corrupt (incorrect term count).\n");
        return 0;
    }

    /* Recalculate the statistics from the posting lists. */
    long *doc_total = calloc((size_t)ndocs, sizeof(long));
    long *doc_unique = calloc((size_t)ndocs, sizeof(long));

    if (doc_total == NULL || doc_unique == NULL) {
        free(doc_total);
        free(doc_unique);
        printf("Out of memory.\n");
        return 0;
    }

    for (int i = 0; i < HASH_SIZE; i++) {

        Term *term = g_index.buckets[i];

        while (term != NULL) {

            for (Posting *p = term->head; p != NULL; p = p->next) {

                if (p->doc_id < 0 || p->doc_id >= ndocs ||
                    p->freq < 1) {

                    free(doc_total);
                    free(doc_unique);
                    printf("index.dat is corrupt (invalid posting).\n");
                    return 0;
                }

                      doc_total[p->doc_id] += p->freq;
                      doc_unique[p->doc_id]++;
            }

            term = term->next;
        }
    }

    /* Compare reconstructed statistics with the document table. */
    for (int i = 0; i < ndocs; i++) {

        if (doc_total[i] != collection.docs[i].total_terms || doc_unique[i] != collection.docs[i].unique_terms) {

            free(doc_total);
            free(doc_unique);

            printf("\nindex.dat is corrupt (posting statistics do not match).\n");
            return 0;
        }
    }

    free(doc_total);
    free(doc_unique);

    /* Only whitespace is allowed after the expected entries. */
    int ch;

    while ((ch = fgetc(f)) != EOF) {

        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {

            printf("\nindex.dat is corrupt (unexpected extra content).\n");
            return 0;
        }
    }

    if (ferror(f)) {
        printf("Error reading index.dat.\n");
        return 0;
    }

    return 1;
}

/* Load index.dat.
   The new data is read into empty structures. The old collection and index
   are only thrown away if the whole file is valid. */
static void load_index(void) {

    FILE *f = fopen("index.dat", "r");

    if (f == NULL) {
        printf("\nindex.dat not found. Save an index first.\n");
        return;
    }

    int stopwords = 0;
    int ndocs = 0;

    if (!read_index_header(f, &stopwords, &ndocs)) {
        printf("\nindex.dat is corrupt or has an unknown format.\n");
        fclose(f);
        return;
    }

    // Step 1: keep a copy of the current data
    SavedState saved;

    saved.idx = malloc(sizeof *saved.idx);

    if (saved.idx == NULL) {
        printf("Out of memory.\n");
        fclose(f);
        return;
    }

    saved.coll = collection;
    memcpy(saved.idx, &g_index, sizeof g_index);
    saved.stopwords = use_stopwords;
    saved.built = index_built;

    // Step 2: start from empty and read the file
    memset(&collection, 0, sizeof collection);
    memset(&g_index, 0, sizeof g_index);
    index_built = 0;
    use_stopwords = stopwords;

    int ok = read_index_body(f, ndocs);

    fclose(f);

    if (ok) {

        // Step 3a: success - the saved copy is no longer needed
        free_index_struct(saved.idx);
        free(saved.idx);
        free(saved.coll.docs);
        clear_last_results();

        index_built = 1;

        printf("\nLoaded index: %d docs, %ld unique terms, %ld postings.\n", collection.count, g_index.unique_terms, g_index.total_postings);

        // The index itself is fine, but the saved file paths may not work from here    
        int unreadable = count_unreadable_docs();

        if (unreadable > 0) {
            printf("Warning: %d of %d document file(s) cannot be opened at their saved paths.\n", unreadable, collection.count);
            printf("Searching still works, but 'View document' and the benchmark need the original files.\n");
            printf("Run the program from the folder you used when the index was saved.\n");
          }
    } 
    else {

        // Step 3b: failure - throw away the half-loaded data and restore the copy
        free_index_struct(&g_index);
        free(collection.docs);

        collection = saved.coll;
        memcpy(&g_index, saved.idx, sizeof g_index);
        use_stopwords = saved.stopwords;
        index_built = saved.built;

        free(saved.idx);

        printf("Current collection and index left unchanged.\n");
    }
}

/* -------------------------------------------------
        SECTION 9: View Document & Benchmarking
   ------------------------------------------------- */

/* Show the first part of a document */
static void view_document(void) {

    if (collection.count == 0) {
        printf("\nLoad a collection first.\n");
        return;
    }

    int id = read_int("\nEnter document ID: ", 0, collection.count - 1, -1);

    if (id < 0) {
        return;
    }

    Document *d = &collection.docs[id];
    long len = 0;
    char *text = read_file(d->path, &len);

    if (text == NULL) {
        printf("Cannot read '%s'.\n", d->path);
        return;
    }

    printf("--- %s (ID %d, %ld bytes, %ld terms, %ld unique) ---\n\n", d->filename, d->id, len, d->total_terms, d->unique_terms);

    if (len == 0) {
        printf("(empty document)\n");
    } 
    else {
        printf("%.1500s", text);        // print at most 1500 characters

        if (len > 1500) {
            printf("\n... [truncated]");
        }

        printf("\n");
    }

    free(text);
}

/* Write text as a CSV field: in quotes, with any " doubled */
static void write_csv_field(FILE *f, const char *text) {

    fputc('"', f);

    for (; *text != '\0'; text++) {

        if (*text == '"') {
            fputc('"', f);
        }

        fputc(*text, f);
    }

    fputc('"', f);
}

/* Is this file empty? (used to decide whether to write a CSV header) */
static int file_is_empty(FILE *f) {

    fseek(f, 0, SEEK_END);

    return ftell(f) == 0;
}

/* Run one search repeatedly and return the average time in milliseconds.
   Method: 0 = linear scan, 1 = hash-table index, 2 = linked-list index (needs 'list').
   At least 'runs' repetitions are done. If the total time is shorter than min_total_ms, the number of repetitions is multiplied by 10 and the timing is repeated, because
   clock() is too coarse to time a search that takes only a few microseconds.
   *runs_done is set to the number of repetitions actually used. */
static double time_search(int method, const ListEntry *list, char terms[][MAX_WORD], int nterms, int runs, double min_total_ms, int *match_count, int *runs_done) {

    int repetitions = runs;

    while (1) {

        clock_t start = clock();

        for (int i = 0; i < repetitions; i++) {

            Result *results;

            if (method == 1) {
                results = search_index(terms, nterms, match_count);
            }
            else if (method == 2) {
                results = search_list_index(list, terms, nterms, match_count);
            }
            else {
                results = search_linear(terms, nterms, match_count);
            }

            free(results);
        }

        clock_t end = clock();

        double total_ms = 1000.0 * (double)(end - start) / CLOCKS_PER_SEC;

        // Long enough to trust (or we have already repeated a million times)
        if (total_ms >= min_total_ms || repetitions >= 1000000) {
            *runs_done = repetitions;
            return total_ms / repetitions;
        }

        repetitions *= 10;
    }
}

/* Compare two sorted result lists.
   Returns 1 if document IDs and scores match, 0 otherwise. */
static int compare_results(const Result *indexed, int indexed_count, const Result *linear, int linear_count) {

    if (indexed_count != linear_count) {
        return 0;
    }

    for (int i = 0; i < indexed_count; i++) {

        /* The same documents must appear in the same order. */
        if (indexed[i].doc_id != linear[i].doc_id) {
            return 0;
        }

        /* Compare scores with a small floating-point tolerance. */
        double difference = indexed[i].score - linear[i].score;

        if (difference < 0.0) {
            difference = -difference;
        }

        double scale = indexed[i].score;

        if (scale < 0.0) {
            scale = -scale;
        }

        if (scale < 1.0) {
            scale = 1.0;
        }

        if (difference > 0.000000001 * scale) {
            return 0;
        }
    }

    return 1;
}

/* Compare indexed search with linear search and save the result to benchmark.csv */
static void benchmark(void) {

    if (!index_built) {
        printf("\nBuild or load the index first.\n");
        return;
    }

    char query[LINE_LEN];

    if (!read_line("\nBenchmark query: ", query, sizeof query)) {
        return;
    }

    char terms[MAX_QUERY_TERMS][MAX_WORD];
    int nterms = parse_query(query, terms);

    if (nterms == 0) {
        printf("Query is empty after normalization.\n");
        return;
    }

    // The linear scan reads the original files, so every one of them must be readable.
    // Otherwise the comparison (and the data saved to benchmark.csv) would be wrong.
    int unreadable = count_unreadable_docs();

    if (unreadable > 0) {
        printf("\nCannot benchmark: %d document file(s) cannot be opened, so the linear scan\n", unreadable);
        printf("would not be a fair comparison.\n");
        printf("Run the program from the folder used when the index was built, or rebuild the index.\n");
        return;
    }              

    int runs = read_int("Number of repetitions (1-1000): ", 1, 1000, 10);

    // Use term-frequency scoring for both, so the work is the same
    int saved_mode = scoring_mode;

    scoring_mode = 1;

    int matches_indexed = 0;
    int matches_linear = 0;
    int indexed_runs = 0;
    int linear_runs = 0;

    // The indexed search takes only microseconds, so it is repeated until the total time is at least 50 ms (long enough for clock() to measure). 
    // The linear scan is slow enough to be timed with the number of repetitions the user asked for.              
    double indexed_ms = time_search(1, NULL, terms, nterms, runs, 50.0, &matches_indexed, &indexed_runs);
    double linear_ms = time_search(0, NULL, terms, nterms, runs, 0.0, &matches_linear, &linear_runs);

    scoring_mode = saved_mode;

    printf("\nQuery '%s' (%d term(s), %d run(s), %d document(s))\n", query, nterms, runs, collection.count);
    printf("Indexed search : %.4f ms/query (%d matches, %d runs)\n", indexed_ms, matches_indexed, indexed_runs);
    printf("Linear scan    : %.4f ms/query (%d matches, %d runs)\n", linear_ms, matches_linear, linear_runs);

    if (indexed_ms > 0.0) {
        printf("Speed-up       : %.1fx\n", linear_ms / indexed_ms);
    } 
    else {
        printf("Indexed search too fast to measure; increase repetitions.\n");
    }

    // Both methods must find the same documents
    /* Run both searches once more to compare their actual results.
       These extra searches are not included in the benchmark timings. */
          int check_indexed_count = 0;
          int check_linear_count = 0;

          Result *indexed_results = search_index(terms, nterms, &check_indexed_count);

          Result *linear_results = search_linear(terms, nterms, &check_linear_count);

          if (check_indexed_count < 0 || check_linear_count < 0)  {

                    printf("Verification   : Could not run (out of memory).\n");
          }
          else if (compare_results(indexed_results, check_indexed_count, linear_results, check_linear_count)) {

                    printf("Verification   : PASS - document IDs and scores match.\n");
          }
          else {
                    printf("Verification   : WARNING - search results differ!\n");
          }

          free(indexed_results);
          free(linear_results);


          FILE *f = fopen("benchmark.csv", "a");     // "a" = add to the end of the file

          if (f == NULL) {
                    return;
          }

          if (file_is_empty(f)) {
                    fprintf(f, "query,terms,docs,runs,indexed_ms,linear_ms,matches_indexed,matches_linear\n");
          }

          // 'runs' is the number of repetitions of the linear scan (the indexed search used more)        
          write_csv_field(f, query);
          fprintf(f, ",%d,%d,%d,%.6f,%.6f,%d,%d\n", nterms, collection.count, runs, indexed_ms, linear_ms, matches_indexed, matches_linear);

          fclose(f);

          printf("\nResult appended to benchmark.csv\n");
}

/* ---- Retrieval quality: Precision@K, Recall@K, MRR ----

   Queries file : one query per line:  <query_id> <query text>
   Qrels file   : one judgment per line (spaces, tabs or commas between fields):
                    <query_id> <doc_name>
                    <query_id> <doc_name> <relevance>
                    <query_id> <iter> <doc_name> <relevance>      (TREC style)
                  <doc_name> is a file name with or without ".txt".
                  A document counts as relevant if relevance > 0 (or is missing).
                  Lines that do not start with a number are ignored.
*/

// "Query qid says document doc_id is relevant"
typedef struct {
    int qid;
    int doc_id;
} Qrel;

// The result of running one query
typedef struct {
    int nterms;
    int hits;           // relevant documents in the top K
    double precision;
    double recall;
    double rr;          // reciprocal rank = 1 / (rank of first relevant document)
    double ms;          // search time
} QueryScore;

// Totals over all queries
typedef struct {
    int evaluated;
    int skipped;        // queries that have no relevant document in the qrels file
    int malformed;      // lines that do not start with a query ID
    double sum_precision;
    double sum_recall;
    double sum_rr;
    double total_ms;
    double max_ms;
} QualityTotals;

/* Find a document by file name (with or without .txt). 
   Returns its ID, or -1. */
static int find_doc_by_name(const char *name) {

    size_t name_len = strlen(name);

    for (int i = 0; i < collection.count; i++) {

        const char *filename = collection.docs[i].filename;
        size_t file_len = strlen(filename);

        if (strcmp(filename, name) == 0) {
            return i;
        }

        // Same name without the ".txt" at the end?
        if (file_len > 4 && name_len == file_len - 4 &&
            strncmp(filename, name, name_len) == 0) {
            return i;
        }
    }

    return -1;
}

/* Read one line of the qrels file. Returns 1 if it holds a judgment, 0 to skip it.
   The line is modified (split into pieces). */
static int parse_qrel_line(char *line, int *qid, const char **docname, int *relevance) {

    // Treat commas and tabs like spaces
    for (char *c = line; *c != '\0'; c++) {

        if (*c == ',' || *c == '\t') {
            *c = ' ';
        }
    }

    // Split into at most 4 fields
    char *field[4];
    int nfields = 0;
    char *piece = strtok(line, " ");

    while (piece != NULL && nfields < 4) {
        field[nfields] = piece;
        nfields++;
        piece = strtok(NULL, " ");
    }

    if (nfields < 2) {
        return 0;
    }

    // The first field must be a number (this skips header lines)
    char *end;
    long id = strtol(field[0], &end, 10);

    if (end == field[0] || *end != '\0') {
        return 0;
    }

    *qid = (int)id;
    *relevance = 1;

    if (nfields == 2) {
        *docname = field[1];
    }
    else if (nfields == 3) {
        *docname = field[1];
        *relevance = (int)strtol(field[2], NULL, 10);
    } 
    else {
        *docname = field[2];
        *relevance = (int)strtol(field[3], NULL, 10);
    }

    return 1;
}

/* Read the qrels file into an array of Qrel.
   Returns 1 on success, 0 on failure. The caller must free(*out). */
static int load_qrels(const char *path, Qrel **out, int *out_count, int *unmatched) {

    FILE *f = fopen(path, "r");

    if (f == NULL) {
        return 0;
    }

    Qrel *qrels = NULL;
    int count = 0;
    int capacity = 0;
    char line[LINE_LEN];

    *unmatched = 0;

    while (read_line_from(f, line, sizeof line)) {

        int qid;
        int relevance;
        const char *docname;

        if (!parse_qrel_line(line, &qid, &docname, &relevance) || relevance <= 0) {
            continue;
        }

        int doc_id = find_doc_by_name(docname);

        if (doc_id < 0) {
            (*unmatched)++;     // the document is not in the loaded collection
            continue;
        }

        // Make the array bigger when it is full
        if (count >= capacity) {

            int new_capacity;

            // Start at 256 if the array is empty, otherwise, double the current size      
            if (capacity == 0) {
                  new_capacity = 256;
            }
            else {
                  new_capacity = capacity * 2;
            }
                  
            Qrel *bigger = realloc(qrels, (size_t)new_capacity * sizeof *qrels);

            if (bigger == NULL) {
                free(qrels);
                fclose(f);
                return 0;
            }

            qrels = bigger;
            capacity = new_capacity;
        }

        qrels[count].qid = qid;
        qrels[count].doc_id = doc_id;
        count++;
    }

    fclose(f);

    *out = qrels;
    *out_count = count;

    return 1;
}

/* Mark which documents are relevant to one query (rel_flag[doc] = 1).
   Returns how many relevant documents there are. */
static int mark_relevant_docs(const Qrel *qrels, int nqrels, int qid, char *rel_flag) {

    memset(rel_flag, 0, (size_t)collection.count);

    int total = 0;

    for (int i = 0; i < nqrels; i++) {

        if (qrels[i].qid == qid && rel_flag[qrels[i].doc_id] == 0) {
            rel_flag[qrels[i].doc_id] = 1;
            total++;
        }
    }

    return total;
}

// Look at a ranked result list: count relevant documents in the top K, and find the reciprocal rank of the first relevant document. 
static void measure_ranking(const Result *results, int count, int k, const char *rel_flag, int *hits, double *rr) {

    *hits = 0;
    *rr = 0.0;

    for (int i = 0; i < count; i++) {

        // Nothing more to learn once we are past K and have found the first relevant one
        if (i >= k && *rr > 0.0) {
            break;
        }

        if (rel_flag[results[i].doc_id]) {

            if (*rr == 0.0) {
            // Reciprocal rank: first relevant document at rank 1 gives 1.0, at rank 2 gives 0.5, at rank 5 gives 0.2.
            // MRR is the average of this over all queries.
                *rr = 1.0 / (double)(i + 1);
            }

            if (i < k) {
                (*hits)++;
            }
        }
    }
}

// Run one query and score it. Returns 1 on success, 0 if out of memory. 
static int score_one_query(const char *text, int k, const char *rel_flag, int total_relevant, QueryScore *score) {

    char terms[MAX_QUERY_TERMS][MAX_WORD];
    int count = 0;
    Result *results = NULL;

    score->nterms = parse_query(text, terms);

    clock_t start = clock();

    if (score->nterms > 0) {
        results = search_index(terms, score->nterms, &count);
    }

    clock_t end = clock();

    if (count < 0) {
        return 0;
    }

    score->ms = 1000.0 * (double)(end - start) / CLOCKS_PER_SEC;

    measure_ranking(results, count, k, rel_flag, &score->hits, &score->rr);
    free(results);

    // Precision@K = relevant documents in the top K / K.
    // Recall@K    = relevant documents in the top K / ALL relevant documents.
    score->precision = (double)score->hits / (double)k;
    score->recall = (double)score->hits / (double)total_relevant;

    return 1;
}

/* Print the averages and add a row to quality.csv */
static void report_quality(const QualityTotals *t, int k) {

    double n = (double)t->evaluated;
    double mean_precision = t->sum_precision / n;
    double mean_recall = t->sum_recall / n;
    double mrr = t->sum_rr / n;
    double avg_ms = t->total_ms / n;
    double throughput = 0.0;

    if (t->total_ms > 0.0) {
        throughput = 1000.0 * n / t->total_ms;
    }

    const char *mode_name ;
    if (scoring_mode == 2) {
          mode_name = "TF-IDF";
    }
    else {
          mode_name = "Term Frequency";
    }              

    printf("\nScoring: %s | %d queries evaluated (%d skipped: no judgments, %d malformed)\n", mode_name, t->evaluated, t->skipped, t->malformed);
    printf("Precision@%d : %.4f\n", k, mean_precision);
    printf("Recall@%d    : %.4f\n", k, mean_recall);
    printf("MRR          : %.4f\n", mrr);
    printf("Avg latency  : %.4f ms\n", avg_ms);
    printf("Max latency  : %.4f ms\n", t->max_ms);

    if (throughput > 0.0) {
        printf("Throughput  : %.1f queries/s\n", throughput);
    } 
    else {
        printf("Throughput  : Too fast to measure with clock()\n");
    }

    FILE *f = fopen("quality.csv", "a");

    if (f == NULL) {
        return;
    }

    if (file_is_empty(f)) {
        fprintf(f, "scoring,k,queries_evaluated,queries_skipped,precision_at_k,recall_at_k," "mrr,avg_latency_ms,max_latency_ms,throughput_qps\n");
    }

    fprintf(f, "%s,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.2f\n", (scoring_mode == 2) ? "tfidf" : "tf", k, t->evaluated, t->skipped, mean_precision, mean_recall, mrr, avg_ms, t->max_ms, throughput);

    fclose(f);

    printf("Summary appended to quality.csv (per-query rows in quality_queries.csv)\n");
}

/* Is the line empty or only spaces? */
static int is_blank_line(const char *line) {

    while (*line == ' ' || *line == '\t') {
        line++;
    }

    return *line == '\0';
}

/* Run all queries in a file and report Precision@K, Recall@K and MRR */
static void evaluate_quality(void) {

    if (!index_built || collection.count == 0) {
        printf("Build or load the index first.\n");
        return;
    }

    char query_path[PATH_LEN];
    char qrels_path[PATH_LEN];

    if (!read_line("Queries file (<query_id> <text> per line): ", query_path, sizeof query_path) || !read_line("Qrels file (relevance judgments): ", qrels_path, sizeof qrels_path)) {
        return;
    }

    int k = read_int("K for Precision@K / Recall@K (1-100): ", 1, 100, 10);

    // Load the relevance judgments
    Qrel *qrels = NULL;
    int nqrels = 0;
    int unmatched = 0;

    if (!load_qrels(qrels_path, &qrels, &nqrels, &unmatched)) {
        printf("Cannot read qrels file '%s'.\n", qrels_path);
        return;
    }

    if (unmatched > 0) {
        printf("\nNote: %d judgment(s) ignored (document name not in the collection).\n", unmatched);
    }

    if (nqrels == 0) {
        printf("No usable relevance judgments found.\n");
        free(qrels);
        return;
    }

    FILE *query_file = fopen(query_path, "r");
    char *rel_flag = malloc((size_t)collection.count);

    if (query_file == NULL || rel_flag == NULL) {
        printf("Cannot read queries file '%s' (or out of memory).\n", query_path);

        if (query_file != NULL) {
            fclose(query_file);
        }

        free(rel_flag);
        free(qrels);
        return;
    }

    // One row per query is written here as evidence (the file is overwritten each run)
    FILE *per_query = fopen("quality_queries.csv", "w");

    if (per_query != NULL) {
        fprintf(per_query, "query_id,terms,relevant_total,relevant_in_top_k,""precision,recall,reciprocal_rank,latency_ms\n");
    }

    QualityTotals totals = {0};
    int out_of_memory = 0;
    char line[LINE_LEN];

    while (read_line_from(query_file, line, sizeof line)) {

        if (is_blank_line(line)) {
            continue;
        }

        // Split the line into the query ID and the query text
        char *end;
        long qid = strtol(line, &end, 10);

        if (end == line || (*end != ' ' && *end != '\t' && *end != ',' && *end != '\0')) {

         totals.malformed++;
         continue;
        }

        while (*end == ' ' || *end == '\t' || *end == ',') {
            end++;
        }

        // Which documents are relevant to this query?
        int total_relevant = mark_relevant_docs(qrels, nqrels, (int)qid, rel_flag);

        if (total_relevant == 0) {
            totals.skipped++;
            continue;
        }

        // Run the query and measure it
        QueryScore score;

        if (!score_one_query(end, k, rel_flag, total_relevant, &score)) {
            out_of_memory = 1;
            break;
        }

        totals.evaluated++;
        totals.sum_precision += score.precision;
        totals.sum_recall += score.recall;
        totals.sum_rr += score.rr;
        totals.total_ms += score.ms;

        if (score.ms > totals.max_ms) {
            totals.max_ms = score.ms;
        }

        if (per_query != NULL) {
            fprintf(per_query, "%ld,%d,%d,%d,%.6f,%.6f,%.6f,%.6f\n", qid, score.nterms, total_relevant, score.hits, score.precision, score.recall, score.rr, score.ms);
        }
    }

    fclose(query_file);
    free(rel_flag);
    free(qrels);

    if (per_query != NULL) {
        fclose(per_query);
    }

    if (out_of_memory) {
        printf("Out of memory during evaluation.\n");
    } 
    else if (totals.evaluated == 0) {
        printf("No queries could be evaluated (%d without judgments, %d malformed).\n", totals.skipped, totals.malformed);
    } 
    else {
        report_quality(&totals, k);
    }
}

/* --------------------------------------------------------
        SECTION 9b: Hash Table vs Linked-List Index
   -------------------------------------------------------- */

// Measure how full the hash table is: how many buckets hold at least one word, and how long the longest chain is 
static void chain_statistics(int *used_buckets, int *longest_chain) {

    *used_buckets = 0;
    *longest_chain = 0;

    for (int b = 0; b < HASH_SIZE; b++) {

        int length = 0;

        for (const Term *term = g_index.buckets[b]; term != NULL; term = term->next) {
            length++;
        }

        if (length > 0) {
            (*used_buckets)++;
        }

        if (length > *longest_chain) {
            *longest_chain = length;
        }
    }
}

/* Time looking up 'n' words one after another, in the linked list (use_list = 1) or in the hash table (use_list = 0).
   Repeats until the total time is at least 50 ms, because clock() is too coarse for less.
   Returns the average time of ONE lookup in microseconds.
   *all_found is set to 1 if every lookup found its word (it always should). */
static double time_lookups(int use_list, const ListEntry *list, const char **words, int n, int *all_found) {

    int repetitions = 1;

    while (1) {

        long found = 0;
        clock_t start = clock();

        for (int r = 0; r < repetitions; r++) {

            for (int i = 0; i < n; i++) {

                if (use_list) {
                    found += (find_in_list(list, words[i]) != NULL);
                }
                else {
                    found += (find_term(words[i]) != NULL);
                }
            }
        }

        clock_t end = clock();

        double total_ms = 1000.0 * (double)(end - start) / CLOCKS_PER_SEC;
        long lookups = (long)repetitions * n;

        if (total_ms >= 50.0 || repetitions >= 100000) {
            *all_found = (found == lookups);
            return 1000.0 * total_ms / (double)lookups;     // ms -> microseconds, per lookup
        }

        repetitions *= 10;
    }
}

/* Compare the hash-table index with a plain linked-list index: memory used, time to look up words, and time to run a search.
   The results are also appended to structure_comparison.csv. */
static void compare_index_structures(void) {

    if (!index_built) {
        printf("\nBuild or load the index first.\n");
        return;
    }

    if (g_index.unique_terms == 0) {
        printf("\nThe index contains no words to compare.\n");
        return;
    }

    char query[LINE_LEN];

    if (!read_line("\nQuery for the search comparison: ", query, sizeof query)) {
        return;
    }

    char terms[MAX_QUERY_TERMS][MAX_WORD];
    int nterms = parse_query(query, terms);

    if (nterms == 0) {
        printf("Query is empty after normalization.\n");
        return;
    }

    // Step 1: Build the linked-list index from the hash table
    ListEntry *list = NULL;
    long list_count = 0;

    clock_t build_start = clock();

    if (!build_list_index(&list, &list_count)) {
        printf("Out of memory while building the linked-list index.\n");
        return;
    }

    double list_build_ms = 1000.0 * (double)(clock() - build_start) / CLOCKS_PER_SEC;

    // Step 2: Pick up to 2000 words, spread evenly along the list (so the average position is about the middle). Looking up every word would take far too long on a big index.
    int sample;
    if (list_count < 2000) {
        sample = (int)list_count;
    }
    else {
        sample = 2000;
    }           
                  
    const char **words = malloc((size_t)sample * sizeof *words);

    if (words == NULL) {
        printf("Out of memory.\n");
        free_list_index(list);
        return;
    }

    int taken = 0;
    long position = 0;

    for (const ListEntry *entry = list; entry != NULL && taken < sample; entry = entry->next) {

        // Take this word when its position reaches the next evenly spaced slot
        if ((long long)position * sample / list_count == taken) {
            words[taken] = entry->word;
            taken++;
        }

        position++;
    }

    // Step 3: Measure
    int used_buckets = 0;
    int longest_chain = 0;

    chain_statistics(&used_buckets, &longest_chain);

    double hash_kb = ((double)sizeof g_index.buckets + (double)g_index.unique_terms * sizeof(Term)) / 1024.0;
    double list_kb = ((double)list_count * sizeof(ListEntry)) / 1024.0;

    int hash_found = 0;
    int list_found = 0;
    double hash_us = time_lookups(0, NULL, words, sample, &hash_found);
    double list_us = time_lookups(1, list, words, sample, &list_found);

    int hash_matches = 0;
    int list_matches = 0;
    int hash_runs = 0;
    int list_runs = 0;
    double hash_ms = time_search(1, NULL, terms, nterms, 1, 50.0, &hash_matches, &hash_runs);
    double list_ms = time_search(2, list, terms, nterms, 1, 50.0, &list_matches, &list_runs);

    // Both indexes must give exactly the same results for the query
    int check_hash_count = 0;
    int check_list_count = 0;
    Result *hash_results = search_index(terms, nterms, &check_hash_count);
    Result *list_results = search_list_index(list, terms, nterms, &check_list_count);

    // Step 4: Show the results
    printf("\n=== Hash table vs linked-list index ===\n");
    printf("Words in the index : %ld (hash table has %d buckets)\n", list_count, HASH_SIZE);

    printf("\nHash table structure\n");
    printf("Buckets in use     : %d of %d\n", used_buckets, HASH_SIZE);
    printf("Longest chain      : %d word(s)\n", longest_chain);
    printf("Average chain      : %.2f word(s) per used bucket\n", (double)list_count / (double)used_buckets);
    printf("Memory (estimate)  : %.2f KB\n", hash_kb);

    printf("\nLinked-list structure\n");
    printf("Memory (estimate)  : %.2f KB\n", list_kb);
    printf("Time to build      : %.4f ms\n", list_build_ms);
    printf("(Memory counts only the lookup structure; the words and postings are shared)\n");

    printf("\nWord lookup (%d words spread along the list, average of many repetitions)\n", sample);
    printf("Hash table         : %.4f microseconds per lookup\n", hash_us);
    printf("Linked list        : %.4f microseconds per lookup\n", list_us);

    if (hash_us > 0.0) {
        printf("Hash table is      : %.1fx faster\n", list_us / hash_us);
    }

    if (!hash_found || !list_found) {
        printf("WARNING: some lookups did not find their word - check for a bug!\n");
    }

    printf("\nSearch for '%s' (%d term(s))\n", query, nterms);
    printf("Hash table         : %.4f ms/query (%d matches, average of %d runs)\n", hash_ms, hash_matches, hash_runs);
    printf("Linked list        : %.4f ms/query (%d matches, average of %d runs)\n", list_ms, list_matches, list_runs);

    if (check_hash_count < 0 || check_list_count < 0) {
        printf("Verification       : Could not run (out of memory).\n");
    }
    else if (compare_results(hash_results, check_hash_count, list_results, check_list_count)) {
        printf("Verification       : PASS - both indexes return the same documents and scores.\n");
    }
    else {
        printf("Verification       : WARNING - the two indexes returned different results!\n");
    }

    printf("\nTrade-off: the hash table uses more memory (a big bucket array) but looks a word\n");
    printf("up in about the same time however many words there are. The linked list is simpler\n");
    printf("and smaller, but its lookup time grows with the number of words.\n");

    // Step 5: save the numbers as evidence for the report
    FILE *f = fopen("structure_comparison.csv", "a");

    if (f != NULL) {

        if (file_is_empty(f)) {
            fprintf(f, "query,words_in_index,buckets_used,longest_chain,hash_memory_kb,list_memory_kb," "sample_words,hash_lookup_us,list_lookup_us,hash_search_ms,list_search_ms\n");
        }

        write_csv_field(f, query);
        fprintf(f, ",%ld,%d,%d,%.2f,%.2f,%d,%.6f,%.6f,%.6f,%.6f\n", list_count, used_buckets, longest_chain, hash_kb, list_kb, sample, hash_us, list_us, hash_ms, list_ms);

        fclose(f);

        printf("\nResult appended to structure_comparison.csv\n");
    }

    free(hash_results);
    free(list_results);
    free(words);
    free_list_index(list);
}

/* ------------------------------------------------
        SECTION 10: Settings and Configuration
   ------------------------------------------------ */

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

/* ----------------------------------------------
              SECTION 11: Menu & Main
   ---------------------------------------------- */
static void run_menu(void) {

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
        printf("11. Retrieval quality evaluation (P@K, R@K, MRR)\n");
        printf("12. Compare hash table vs linked-list index\n");          
        printf("0. Exit\n");
        printf("=====================\n");

        choice = read_int("Enter your choice: ", 0, 12, 0);     // end of input => 0 => exit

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
            case 11: evaluate_quality();  
                      break;
            case 12: compare_index_structures();
                      break;     
            case 0:  printf("\nExiting program\n"); 
                      break;
        }

    } while (choice != 0);
}  

/* ---------------- GTK3 FRONTEND ---------------- */
#include <gtk/gtk.h>
typedef void (*PageNavigateFunc) (const char *page, gpointer user_data);

static GtkWidget *page_title, *page_description, *page_tag;
static GtkWidget *workspace, *page_content;

/* Widgets whose values are needed by callback and are recreated whenever the user navigates to another page. */
static GtkWidget *search_entry, *search_output;
static GtkWidget *documents_output, *document_combo;
static GtkWidget *index_output, *statistics_output;
static GtkWidget *queries_path_entry, *qrels_path_entry, *evaluation_k;
static GtkWidget *evaluation_output, *benchmark_entry, *benchmark_runs;
static GtkWidget *settings_results, *settings_scoring, *settings_stopwords;
static GtkWidget *settings_status;

/* Main GTK window */
static GtkWidget *main_window;

GtkWidget *pages_create(void);
void pages_show_page(const char *page);
GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data);
void styles_apply(GtkWidget *window);

/* ---------- Common GUI helpers ---------- */

static GtkWidget *make_label(const char *text, const char *css_class){
          GtkWidget *label = gtk_label_new(text);
          gtk_label_set_xalign(GTK_LABEL(label), 0.0f);

          if (css_class) {
                    gtk_style_context_add_class(gtk_widget_get_style_context(label), css_class);
          }
          return label;
}


static GtkWidget *make_button(const char *text, GCallback callback){
          GtkWidget *button = gtk_button_new_with_label(text);

          if(callback){
                    g_signal_connect(button, "clicked", callback, NULL);
          }
          return button;
}


static GtkWidget *make_panel(void){
          GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

          gtk_container_set_border_width(GTK_CONTAINER(box), 16);

          gtk_style_context_add_class(gtk_widget_get_style_context(box), "panel");

          return box;
}


static GtkWidget *make_text_output(gint height) {
    GtkWidget *view = gtk_text_view_new();

    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), FALSE);

    /* Keep columns aligned and allow horizontal scrolling. */
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_NONE);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);

    gtk_widget_set_size_request(scroll, -1, height);

    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scroll),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_AUTOMATIC
    );

    gtk_container_add(GTK_CONTAINER(scroll), view);

    return scroll;
}
static GtkTextView *text_view_from_scroll(GtkWidget *scroll) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(scroll));
    GtkWidget *view = children ? GTK_WIDGET(children->data) : NULL;
    
    g_list_free(children);

    if (!view || !GTK_IS_TEXT_VIEW(view)) {
        return NULL;
    }
          return GTK_TEXT_VIEW(view);
}

static void set_output(GtkWidget *scroll, const char *text) {
          if (!scroll) {
                    return;
          }

          GtkTextView *view = text_view_from_scroll(scroll);

          if(view) {
                    gtk_text_buffer_set_text(gtk_text_view_get_buffer(view), text ? text: "", -1);
          }
}


/* Handles searches submitted through the GUI */
static void on_gui_search_clicked(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;

    /* Check whether an index is available. */
    if (!index_built || collection.count == 0) {
        set_output(search_output, "Build or load the index first.");
        return;
    }

    /* Read the query entered in the GUI. */
    const char *raw_query =
        gtk_entry_get_text(GTK_ENTRY(search_entry));

    if (raw_query[0] == '\0') {
        set_output(search_output, "Please enter a search query.");
        return;
    }

    /* Convert the query into normalised search terms. */
    char query_terms[MAX_QUERY_TERMS][MAX_WORD];
    int term_count = parse_query(raw_query, query_terms);

    if (term_count == 0) {
        set_output(
            search_output,
            "Query is empty or contains only stopwords/punctuation."
        );
        return;
    }

    /* Perform the search and measure its execution time. */
    int result_count = 0;

    clock_t start = clock();

    Result *results =
        search_index(query_terms, term_count, &result_count);

    clock_t end = clock();

    if (result_count < 0) {
        set_output(search_output, "Memory allocation failed.");
        return;
    }

    double elapsed_ms =
        1000.0 * (double)(end - start) / CLOCKS_PER_SEC;

    /* Capture the formatted results for the GUI output. */
    FILE *temp = tmpfile();

    if (!temp) {
        free(results);
        set_output(search_output, "Unable to generate search results.");
        return;
    }

    fprintf(temp, "Query: %s\n\n", raw_query);

    fprintf(temp, "Normalised query terms:");

    for (int i = 0; i < term_count; i++) {
        fprintf(temp, " %s", query_terms[i]);
    }

    fprintf(temp, "\n\n");

    print_results(
        temp,
        query_terms,
        term_count,
        results,
        result_count,
        max_search_results
    );

    fprintf(temp, "\nSearch time: %.4f ms\n", elapsed_ms);

    fflush(temp);
    rewind(temp);

    GString *output = g_string_new(NULL);
    char buffer[1024];
    size_t bytes;

    while ((bytes = fread(buffer, 1, sizeof(buffer), temp)) > 0) {
        g_string_append_len(output, buffer, bytes);
    }

    fclose(temp);

    set_output(search_output, output->str);
    g_string_free(output, TRUE);

    /* Store the latest search for report generation. */
    clear_last_results();

    last_results = results;
    last_count = result_count;
    last_nterms = term_count;
    last_scoring_mode = scoring_mode;
    last_max_results = max_search_results;

    for (int i = 0; i < term_count; i++) {
        strcpy(last_terms[i], query_terms[i]);
    }

    snprintf(last_query, sizeof(last_query), "%s", raw_query);
}


// Refreshes the statistics page using the existing statistics functions
static void refresh_statistics_view(void)
{
    if (!statistics_output) return;

    if (collection.count == 0) {
        set_output(
            statistics_output,
            "No collection loaded.\nLoad a document folder first."
        );
        return;
    }

    FILE *temp = tmpfile();

    if (!temp) {
        set_output(statistics_output, "Unable to generate statistics.");
        return;
    }

    write_stats(temp, 0);
    fflush(temp);
    rewind(temp);

    GString *output = g_string_new(NULL);
    char buffer[1024];
    size_t bytes;

    while ((bytes = fread(buffer, 1, sizeof(buffer), temp)) > 0) {
        g_string_append_len(output, buffer, bytes);
    }

    set_output(statistics_output, output->str);

    g_string_free(output, TRUE);
    fclose(temp);
}

/* Append a line to a GString */
static void append_line(GString *s, const char *line)
{
    g_string_append(s, line ? line : "");
    g_string_append_c(s, '\n');
}

/* Opens a file chooser for the queries or qrels file */
static void on_choose_eval_file_clicked(GtkButton *button, gpointer data)
{
    GtkWidget *entry = GTK_WIDGET(data);
    GtkWidget *parent = gtk_widget_get_toplevel(GTK_WIDGET(button));

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Select Evaluation File",
        GTK_WINDOW(parent),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Open", GTK_RESPONSE_ACCEPT,
        NULL
    );

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *filename =
            gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));

        gtk_entry_set_text(GTK_ENTRY(entry), filename);
        g_free(filename);
    }

    gtk_widget_destroy(dialog);
}


// Runs retrieval evaluation and displays the results in the GUI
static void on_run_evaluation_clicked(GtkButton *button, gpointer data) {

    (void)button;
    (void)data;

    if (!index_built || collection.count == 0) {
        set_output(evaluation_output, "Build or load the index first.");
        return;
    }

    const char *query_path = gtk_entry_get_text(GTK_ENTRY(queries_path_entry));
    const char *qrels_path = gtk_entry_get_text(GTK_ENTRY(qrels_path_entry));
    const char *k_text = gtk_entry_get_text(GTK_ENTRY(evaluation_k));

    char *end;
    long k = strtol(k_text, &end, 10);

    if (query_path[0] == '\0' || qrels_path[0] == '\0') {
        set_output(evaluation_output, "Please select both the queries file and the qrels file.");
        return;
    }

    if (end == k_text || *end != '\0' || k < 1 || k > 100) {
        set_output(evaluation_output, "Please enter a valid K value between 1 and 100.");
        return;
    }

    Qrel *qrels = NULL;
    int nqrels = 0;
    int unmatched = 0;

    if (!load_qrels(qrels_path, &qrels, &nqrels, &unmatched)) {
        set_output(evaluation_output, "Unable to read the qrels file.");
        return;
    }

    if (nqrels == 0) {
        set_output(evaluation_output, "No usable relevance judgments were found.");
        free(qrels);
        return;
    }

    FILE *query_file = fopen(query_path, "r");
    char *rel_flag = malloc((size_t)collection.count);

    if (!query_file || !rel_flag) {
        set_output(evaluation_output, "Unable to open the queries file or allocate memory.");

        if (query_file) fclose(query_file);

        free(rel_flag);
        free(qrels);
        return;
    }

    FILE *per_query = fopen("quality_queries.csv", "w");

    if (per_query) {
        fprintf(per_query, "query_id,terms,relevant_total,relevant_in_top_k,precision,recall,reciprocal_rank,latency_ms\n");
    }

    QualityTotals totals = {0};
    int out_of_memory = 0;
    char line[LINE_LEN];

    while (read_line_from(query_file, line, sizeof line)) {

        if (is_blank_line(line)) continue;

        char *end;
        long qid = strtol(line, &end, 10);

        if (end == line || (*end != ' ' && *end != '\t' && *end != ',' && *end != '\0')) {
            totals.malformed++;
            continue;
        }

        while (*end == ' ' || *end == '\t' || *end == ',') {
            end++;
        }

        int total_relevant = mark_relevant_docs(qrels, nqrels, (int)qid, rel_flag);

        if (total_relevant == 0) {
            totals.skipped++;
            continue;
        }

        QueryScore score;

        if (!score_one_query(end, (int)k, rel_flag, total_relevant, &score)) {
            out_of_memory = 1;
            break;
        }

        totals.evaluated++;
        totals.sum_precision += score.precision;
        totals.sum_recall += score.recall;
        totals.sum_rr += score.rr;
        totals.total_ms += score.ms;

        if (score.ms > totals.max_ms) {
            totals.max_ms = score.ms;
        }

        if (per_query) {
            fprintf(per_query, "%ld,%d,%d,%d,%.6f,%.6f,%.6f,%.6f\n",
                qid, score.nterms, total_relevant, score.hits,
                score.precision, score.recall, score.rr, score.ms);
        }
    }

    fclose(query_file);
    free(rel_flag);
    free(qrels);

    if (per_query) fclose(per_query);

    GString *output = g_string_new(NULL);

    if (unmatched > 0) {
        g_string_append_printf(output, "%d judgment(s) ignored because the document was not in the collection.\n\n", unmatched);
    }

    if (out_of_memory) {
        g_string_append(output, "Out of memory during evaluation.");
    } else if (totals.evaluated == 0) {
        g_string_append_printf(output,
            "No queries could be evaluated.\nSkipped: %d\nMalformed: %d",
            totals.skipped, totals.malformed);
    } else {

        double n = (double)totals.evaluated;
        double precision = totals.sum_precision / n;
        double recall = totals.sum_recall / n;
        double mrr = totals.sum_rr / n;
        double avg_ms = totals.total_ms / n;
        double throughput = totals.total_ms > 0.0 ? 1000.0 * n / totals.total_ms : 0.0;

        g_string_append_printf(output,
            "Evaluation completed successfully!\n\n"
            "Scoring mode: %s\n"
            "Queries evaluated: %d\n"
            "Queries skipped: %d\n"
            "Malformed queries: %d\n\n"
            "Precision@%ld: %.4f\n"
            "Recall@%ld: %.4f\n"
            "MRR: %.4f\n\n"
            "Average latency: %.4f ms\n"
            "Maximum latency: %.4f ms\n"
            "Throughput: %.2f queries/s\n\n"
            "Results saved to quality.csv and quality_queries.csv.",
            scoring_mode == 2 ? "TF-IDF" : "Term Frequency",
            totals.evaluated, totals.skipped, totals.malformed,
            k, precision, k, recall, mrr,
            avg_ms, totals.max_ms, throughput);

        FILE *f = fopen("quality.csv", "a");

        if (f) {
            if (file_is_empty(f)) {
                fprintf(f, "scoring,k,queries_evaluated,queries_skipped,precision_at_k,recall_at_k,mrr,avg_latency_ms,max_latency_ms,throughput_qps\n");
            }

            fprintf(f, "%s,%ld,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.2f\n",
                scoring_mode == 2 ? "tfidf" : "tf",
                k, totals.evaluated, totals.skipped,
                precision, recall, mrr, avg_ms, totals.max_ms, throughput);

            fclose(f);
        }
    }

    set_output(evaluation_output, output->str);
    g_string_free(output, TRUE);
}


static void show_message(const char *title, const char *message, GtkMessageType type){
          GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(main_window), GTK_DIALOG_MODAL, type, GTK_BUTTONS_OK, "%s", message);

          gtk_window_set_title(GTK_WINDOW(dialog), title);

          gtk_dialog_run(GTK_DIALOG(dialog));
          gtk_widget_destroy(dialog);
}


// Page navigation callback
static void on_page_selected(const char *page, gpointer user_data){
  (void)user_data;
  pages_show_page(page);
}
/* ---------- Documents page ---------- */
/* Refreshes the document list and the document selection dropdown. */
static void refresh_documents_view(void) {
    if (!documents_output) return;

    GString *s = g_string_new(NULL);

    if (collection.count == 0) {
        g_string_append(s, "No collection loaded.\n");
        g_string_append(s, "Choose a folder containing .txt files.\n");
    } else {
        g_string_append(s, "ID    Filename                          Terms       Unique terms\n");
        g_string_append(s, "-------------------------------------------------------------------\n");

        for (int i = 0; i < collection.count; i++) {
            g_string_append_printf(s, "%-5d %-34.34s %-11ld %ld\n",
                collection.docs[i].id,
                collection.docs[i].filename,
                collection.docs[i].total_terms,
                collection.docs[i].unique_terms);
        }
    }

    set_output(documents_output, s->str);
    g_string_free(s, TRUE);

    if (document_combo) {
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(document_combo));

        for (int i = 0; i < collection.count; i++) {
            char label[512];

            g_snprintf(label, sizeof label, "%d - %s",
                collection.docs[i].id, collection.docs[i].filename);

            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(document_combo), label);
        }

        gtk_combo_box_set_active(GTK_COMBO_BOX(document_combo), collection.count > 0 ? 0 : -1);
    }
}


// Builds the inverted index for the loaded document collection
static void on_build_index_clicked(GtkButton *button, gpointer data){

          (void)button;
          (void)data;

          // Checks whether a document collection has been loaded
          if(!collection.count){
                    show_message("No collection", "Load a folder of .txt documents on the Documents page first.", GTK_MESSAGE_WARNING);
                    return;
          }

          // Builds the inverted index
          build_index();

          // Displays the index building result
          if(index_built){
          char message[512];

          g_snprintf(message, sizeof message, "Index built successfully!\n\nDocuments: %d\nSkipped: %d\nEmpty: %d\nTotal terms: %ld\nUnique terms: %ld\nPostings: %ld\nBuild time: %.4f seconds\nMemory used: %.2f KB",collection.count, index_skipped, index_empty, g_index.total_terms, g_index.unique_terms,g_index.total_postings, index_build_time, index_memory_kb);

          set_output(index_output, message);
          show_message("Index ready", "The inverted index has been built successfully.", GTK_MESSAGE_INFO);
          }else{
          set_output(index_output, "The index could not be built. Check the terminal output for details.");
          show_message("Index not built", "The index could not be built. Check the terminal output for details.", GTK_MESSAGE_ERROR);
    }
}

// Saves the current inverted index
static void on_save_index_clicked(GtkButton *button, gpointer data){

          (void)button;
          (void)data;

          if(!index_built){
                    show_message("No index", "Build an index before saving it.", GTK_MESSAGE_WARNING);
                    return;
          }

          save_index();

          set_output(index_output, "Save operation completed. Check the terminal for the save status.");
}

// Loads a previously saved inverted index
static void on_load_index_clicked(GtkButton *button, gpointer data){

          (void)button;
          (void)data;

          load_index();

          if(index_built){
                    set_output(index_output, "Load operation completed. Check the terminal for details.");
          }else{
                    set_output(index_output, "No index was loaded. Check the terminal for details.");
          }
}

//Opens a folder chooser and loads the selected document collection 

static void on_choose_folder_clicked(GtkButton *button, gpointer user_data){

          (void)user_data;

          // Gets the main application window
          GtkWidget *parent = gtk_widget_get_toplevel(GTK_WIDGET(button));

          // Creates the folder selection dialog
          GtkWidget *dialog = gtk_file_chooser_dialog_new("Select Document Folder", GTK_WINDOW(parent), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "_Cancel", GTK_RESPONSE_CANCEL, "_Select", GTK_RESPONSE_ACCEPT, NULL);

          if(gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT){
                    char *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));

                    // Loads the selected document collection
                    int count = load_collection_from_folder(folder);

                    g_free(folder);

                    if(count > 0){
                              char message[160];

                              g_snprintf(message, sizeof message, "%d document(s) loaded successfully.\nYou can now build the index from the Index page.", count);

                              show_message("Documents Loaded", message, GTK_MESSAGE_INFO);

                              // Refreshes the document list
                              refresh_documents_view();

                    }else{
                              show_message("Load Failed", "No .txt documents were loaded. Please check the selected folder.", GTK_MESSAGE_WARNING);
                    }
          }

          // Closes the folder selection dialog
          gtk_widget_destroy(dialog);
}



static void on_view_document_clicked(GtkButton *button, gpointer data){

          (void)button;
          (void)data;

          // Checks whether a document collection has been loaded
          if(!collection.count || !document_combo){
                    show_message("No documents", "Load a document collection first.", GTK_MESSAGE_WARNING);
                    return;
          }

          // Gets the selected document from the dropdown menu
          int id = gtk_combo_box_get_active(GTK_COMBO_BOX(document_combo));

          if(id < 0 || id >= collection.count){
                    show_message("No document selected", "Please select a document to preview.", GTK_MESSAGE_WARNING);
                    return;
          }

          // Retrieves the selected document
          Document *d = &collection.docs[id];

          long len = 0;
          char *contents = read_file(d->path, &len);

          if(!contents){
                    show_message("Read error", "The selected document could not be opened.", GTK_MESSAGE_ERROR);
                    return;
          }

          // Creates the document preview output
          GString *s = g_string_new(NULL);

          g_string_append_printf(s, "%s\nID: %d    Size: %ld bytes    Terms: %ld    Unique: %ld\n\n",
                                 d->filename, d->id, len, d->total_terms, d->unique_terms);

          // Displays the document contents
          if(len == 0){
                    g_string_append(s, "(Empty document)");
          }else{
                    g_string_append_len(s, contents, (gssize)(len > 12000 ? 12000 : len));

                    if(len > 12000){
                              g_string_append(s, "\n\n[Preview truncated at 12,000 bytes]");
                    }
          }

          // Updates the document preview area
          set_output(documents_output, s->str);

          // Releases allocated memory
          g_string_free(s, TRUE);
          free(contents);
}


// Main window 
static void activate(GtkApplication *app, gpointer user_data){
  (void)user_data;

  GtkWidget *window = gtk_application_window_new(app);
  main_window = window;
  gtk_window_set_title(GTK_WINDOW(window), "Document Retrieval System");
  gtk_window_set_default_size(GTK_WINDOW(window), 1180, 760);
  gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);

// Applies the application's visual theme and CSS styling 
  styles_apply(window);

// Creates the main horizontal layout to hold the sidebar and page content 
  GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_container_add(GTK_CONTAINER(window), layout);

  // Creates the navigation sidebar and connects it to the page selection callback 
  GtkWidget *sidebar = sidebar_create(on_page_selected, NULL);
  gtk_box_pack_start(GTK_BOX(layout), sidebar, FALSE, FALSE, 0);

  // Create the main content area where the selected page is displayed
  GtkWidget *pages = pages_create();
  gtk_box_pack_start(GTK_BOX(layout), pages, TRUE, TRUE, 0);

  // Displays the completed application window and all its child widgets 
  gtk_widget_show_all(window);
} 

int main(int argc, char **argv /* Creates the GTK application with a unique application identifier */){
  GtkApplication *app = gtk_application_new("com.comp1028.documentretrieval",G_APPLICATION_DEFAULT_FLAGS);

// Connects the application activation siganl to the main window setup function
  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
// Starts the GTK event loop and handles application events 
  int status = g_application_run(G_APPLICATION(app), argc, argv);
// Releases the app after execution is done
  g_object_unref(app);
  return status;
}

// Page management 
static GtkWidget *page_title;
static GtkWidget *page_description;
static GtkWidget *page_tag;
static GtkWidget *workspace;
static GtkWidget *page_content;



// Removes the existing widgets from the dynamic page content area
static void clear_page_content(void) {
    
    // Do not try to access the container before it has been created.
    if (page_content == NULL){
        return;
    }

    // Get a list of all widgests currently inside page_content.
    GList *children = gtk_container_get_children(
    GTK_CONTAINER(page_content)
    );

    // Destroy each widget in the list.
    for (GList *item = children; item != NULL; item = item->next){
        gtk_widget_destroy(GTK_WIDGET(item->data));
    }

    // Free the list after destroying its widgets.
    g_list_free(children);

    // These pointers referred to widgets that have now been destroyed.
    // Reset them so they cannot be accidentally be reused

    search_entry = NULL;
    search_output = NULL;

    documents_output = NULL;
    document_combo = NULL;

    index_output = NULL;
    statistics_output = NULL;
          
    queries_path_entry = NULL;
    qrels_path_entry = NULL;
    evaluation_k = NULL;
    evaluation_output = NULL;
          
    settings_results = NULL;
    settings_scoring = NULL;
    settings_stopwords = NULL;
    settings_status = NULL;      
}

static void on_apply_settings_clicked(GtkButton *button, gpointer data)
{
    int old_stopwords = use_stopwords;
    int new_stopwords;
    int response;

    max_search_results =
        gtk_spin_button_get_value_as_int(
            GTK_SPIN_BUTTON(settings_results));

    scoring_mode =
        gtk_combo_box_get_active(
            GTK_COMBO_BOX(settings_scoring)) + 1;

    new_stopwords =
        gtk_toggle_button_get_active(
            GTK_TOGGLE_BUTTON(settings_stopwords));

    use_stopwords = new_stopwords;

    if (old_stopwords != new_stopwords && collection.count > 0)
    {
        GtkWidget *dialog = gtk_message_dialog_new(
            GTK_WINDOW(gtk_widget_get_toplevel(settings_status)),
            GTK_DIALOG_MODAL,
            GTK_MESSAGE_QUESTION,
            GTK_BUTTONS_YES_NO,
            "Stopword settings changed. Rebuild the index now?"
        );

        response = gtk_dialog_run(GTK_DIALOG(dialog));
        gtk_widget_destroy(dialog);

        if (response == GTK_RESPONSE_YES)
        {
            build_index();
            gtk_label_set_text(
                GTK_LABEL(settings_status),
                "Settings saved. Index rebuild requested."
            );
        }
        else
        {
            index_built = 0;
            gtk_label_set_text(
                GTK_LABEL(settings_status),
                "Settings saved. Please rebuild the index before searching."
            );
        }
    }
    else
    {
        gtk_label_set_text(
            GTK_LABEL(settings_status),
            "Settings saved successfully."
        );
    }
}

static void on_home_quick_access_clicked(GtkButton *button, gpointer data)
{
    (void)data;

    const char *target_page =
        g_object_get_data(G_OBJECT(button), "target-page");

    if (target_page != NULL) {
        pages_show_page(target_page);
    }
}

void pages_show_page(const char *page) {

    // Default page information.
    const char *title = "Document Retrieval";
    const char *description =
        "Your document retrieval workspace";

    // Determine which page the user selected.
    if (g_strcmp0(page, "Home") == 0) {

        title = "Document Retrieval";
        description =
            "A workspace for document indexing, search and information retrieval";

    } else if (g_strcmp0(page, "Search") == 0) {

        title = "Search";
        description =
            "Search the loaded collection and inspect the ranked results";

    } else if (g_strcmp0(page, "Documents") == 0) {

        title = "Documents";
        description =
            "Load a document collection and view individual documents";

    } else if (g_strcmp0(page, "Index") == 0) {

        title = "Index";
        description =
            "Build, save and load the inverted index";

    } else if (g_strcmp0(page, "Statistics") == 0) {

        title = "Statistics";
        description =
            "View collection and indexing statistics";

    } else if (g_strcmp0(page, "Evaluation") == 0) {

        title = "Evaluation";
        description =
            "Review precision, recall and mean reciprocal rank";

    } else if (g_strcmp0(page, "Settings") == 0) {

        title = "Settings";
        description =
            "Configure retrieval mode and result preferences";
    }

    // Update the page heading and description.
    gtk_label_set_text(GTK_LABEL(page_title), title);
    gtk_label_set_text(GTK_LABEL(page_description), description);
    gtk_label_set_text(GTK_LABEL(page_tag), page);

    // IMPORTANT: clear the old page BEFORE creating new widgets.
    clear_page_content();

    // Build the selected page.
    if (g_strcmp0(page, "Home") == 0) {

        GtkWidget *panel = make_panel();

        GtkWidget *heading =
            make_label("Welcome to the Document Retrieval System",
                       "section-title");

        GtkWidget *note =
            make_label(
                "Use the navigation menu to load documents, "
                "build an inverted index and explore information retrieval.",
                "body-copy"
            );

        gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);

        gtk_box_pack_start(
            GTK_BOX(panel), heading, FALSE, FALSE, 0
        );

        gtk_box_pack_start(
            GTK_BOX(panel), note, FALSE, FALSE, 0
        );
          
         /* Quick Access section */
GtkWidget *quick_heading =
    make_label("Quick Access", "section-title");

gtk_box_pack_start(
    GTK_BOX(panel), quick_heading, FALSE, FALSE, 8
);

GtkWidget *quick_grid = gtk_grid_new();

gtk_grid_set_row_spacing(GTK_GRID(quick_grid), 12);
gtk_grid_set_column_spacing(GTK_GRID(quick_grid), 12);

const char *button_labels[] = {
    "Load Documents",
    "Build Index",
    "Search Documents",
    "View Statistics"
};

const char *target_pages[] = {
    "Documents",
    "Index",
    "Search",
    "Statistics"
};

for (int i = 0; i < 4; i++) {

    GtkWidget *button =
        gtk_button_new_with_label(button_labels[i]);

    g_object_set_data(
        G_OBJECT(button),
        "target-page",
        (gpointer)target_pages[i]
    );

    g_signal_connect(
        button,
        "clicked",
        G_CALLBACK(on_home_quick_access_clicked),
        NULL
    );

    gtk_widget_set_hexpand(button, TRUE);

    gtk_grid_attach(
        GTK_GRID(quick_grid),
        button,
        i % 2,
        i / 2,
        1,
        1
        );
}

gtk_box_pack_start(
    GTK_BOX(panel),
    quick_grid,
    FALSE,
    FALSE,
    8
);

        gtk_box_pack_start(
            GTK_BOX(page_content), panel, TRUE, TRUE, 8
        );

    } else if (g_strcmp0(page, "Documents") == 0) {

        GtkWidget *panel = make_panel();

        GtkWidget *choose_button =
            make_button(
                "Choose Document Folder",
                G_CALLBACK(on_choose_folder_clicked)
            );

        gtk_box_pack_start(
            GTK_BOX(panel), choose_button, FALSE, FALSE, 0
        );

        document_combo = gtk_combo_box_text_new();

        gtk_box_pack_start(
            GTK_BOX(panel), document_combo, FALSE, FALSE, 0
        );

        GtkWidget *view_button =
            make_button(
                "View Selected Document",
                G_CALLBACK(on_view_document_clicked)
            );

        gtk_box_pack_start(
            GTK_BOX(panel), view_button, FALSE, FALSE, 0
        );

        documents_output = make_text_output(300);

        gtk_box_pack_start(
            GTK_BOX(panel), documents_output, TRUE, TRUE, 0
        );

        gtk_box_pack_start(
            GTK_BOX(page_content), panel, TRUE, TRUE, 8
        );

        // Refresh the document list when this page is opened.
        refresh_documents_view();

    } else if (g_strcmp0(page, "Index") == 0) {

        GtkWidget *panel = make_panel();

        GtkWidget *heading =
            make_label("Index Management", "section-title");

        gtk_box_pack_start(
            GTK_BOX(panel), heading, FALSE, FALSE, 0
        );

        GtkWidget *note =
            make_label(
                "Build an inverted index from the loaded document "
                "collection or manage a previously saved index.",
                "body-copy"
            );

        gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);

        gtk_box_pack_start(
            GTK_BOX(panel), note, FALSE, FALSE, 0
        );

        GtkWidget *build_button =
            make_button(
                "Build Index",
                G_CALLBACK(on_build_index_clicked)
            );

        GtkWidget *save_button =
            make_button(
                "Save Index",
                G_CALLBACK(on_save_index_clicked)
            );

        GtkWidget *load_button =
            make_button(
                "Load Index",
                G_CALLBACK(on_load_index_clicked)
            );

        gtk_box_pack_start(
            GTK_BOX(panel), build_button, FALSE, FALSE, 0
        );

        gtk_box_pack_start(
            GTK_BOX(panel), save_button, FALSE, FALSE, 0
        );

        gtk_box_pack_start(
            GTK_BOX(panel), load_button, FALSE, FALSE, 0
        );

        index_output = make_text_output(250);

        gtk_box_pack_start(
            GTK_BOX(panel), index_output, TRUE, TRUE, 0
        );

        gtk_box_pack_start(
            GTK_BOX(page_content), panel, TRUE, TRUE, 8
        );

       } else if (g_strcmp0(page, "Search") == 0) {

        GtkWidget *heading = make_label("Document Search", "section-title");
        GtkWidget *note = make_label("Enter keywords to search the indexed document collection.", "body-copy");

        gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);

        gtk_box_pack_start(GTK_BOX(page_content), heading, FALSE, FALSE, 8);
        gtk_box_pack_start(GTK_BOX(page_content), note, FALSE, FALSE, 4);

        search_entry = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(search_entry), "Enter search terms...");

        gtk_box_pack_start(GTK_BOX(page_content), search_entry, FALSE, FALSE, 8);

        GtkWidget *search_button = make_button("Search", G_CALLBACK(on_gui_search_clicked));

        gtk_box_pack_start(GTK_BOX(page_content), search_button, FALSE, FALSE, 4);

        g_signal_connect(search_entry, "activate", G_CALLBACK(on_gui_search_clicked), NULL);

        search_output = make_text_output(350);

        gtk_box_pack_start(GTK_BOX(page_content), search_output, TRUE, TRUE, 8); 
    } else if (g_strcmp0(page, "Statistics") == 0) {

        GtkWidget *heading = make_label("Collection Statistics", "section-title");
        GtkWidget *note = make_label("Overview of your document collection and inverted index.", "body-copy");

        gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);

        gtk_box_pack_start(GTK_BOX(page_content), heading, FALSE, FALSE, 8);
        gtk_box_pack_start(GTK_BOX(page_content), note, FALSE, FALSE, 4);

        statistics_output = make_text_output(450);

        gtk_box_pack_start(GTK_BOX(page_content), statistics_output, TRUE, TRUE, 8);

        refresh_statistics_view();
              
} else if (g_strcmp0(page, "Evaluation") == 0) {

    GtkWidget *panel = make_panel();

    GtkWidget *heading = make_label("Retrieval Evaluation", "section-title");
    GtkWidget *note = make_label(
        "Evaluate retrieval performance using Precision@K, Recall@K and MRR.",
        "body-copy"
    );

    gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);

    gtk_box_pack_start(GTK_BOX(panel), heading, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), note, FALSE, FALSE, 0);

    queries_path_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(queries_path_entry), "Queries file path");

   GtkWidget *queries_button =
    gtk_button_new_with_label("Choose Queries File");

g_signal_connect(
    queries_button,
    "clicked",
    G_CALLBACK(on_choose_eval_file_clicked),
    queries_path_entry
);

    qrels_path_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(qrels_path_entry), "Qrels file path");

    GtkWidget *qrels_button =
    gtk_button_new_with_label("Choose Qrels File");

g_signal_connect(
    qrels_button,
    "clicked",
    G_CALLBACK(on_choose_eval_file_clicked),
    qrels_path_entry
);

    evaluation_k = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(evaluation_k), "10");
    gtk_entry_set_placeholder_text(GTK_ENTRY(evaluation_k), "K (1-100)");

    GtkWidget *run_button = make_button(
        "Run Evaluation",
        G_CALLBACK(on_run_evaluation_clicked)
    );

    evaluation_output = make_text_output(300);

    gtk_box_pack_start(GTK_BOX(panel), queries_path_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), queries_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), qrels_path_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), qrels_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), evaluation_k, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), run_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(panel), evaluation_output, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(page_content), panel, TRUE, TRUE, 8);
} else if (g_strcmp0(page, "Settings") == 0) {

    GtkWidget *heading;
    GtkWidget *note;
    GtkWidget *row;
    GtkWidget *apply_button;

    heading = make_label("Settings", "page-title");
    note = make_label(
        "Customise your document search preferences.",
        "page-description"
    );

    gtk_box_pack_start(
        GTK_BOX(page_content), heading, FALSE, FALSE, 5
    );
    gtk_box_pack_start(
        GTK_BOX(page_content), note, FALSE, FALSE, 10
    );

    /* Maximum search results */
    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);

    gtk_box_pack_start(
        GTK_BOX(row),
        make_label("Maximum search results:", NULL),
        FALSE, FALSE, 5
    );

    settings_results = gtk_spin_button_new_with_range(1, 100, 1);
    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(settings_results),
        max_search_results
    );

    gtk_box_pack_start(
        GTK_BOX(row), settings_results, FALSE, FALSE, 5
    );
    gtk_box_pack_start(
        GTK_BOX(page_content), row, FALSE, FALSE, 8
    );

    /* Scoring mode */
    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);

    gtk_box_pack_start(
        GTK_BOX(row),
        make_label("Scoring mode:", NULL),
        FALSE, FALSE, 5
    );

    settings_scoring = gtk_combo_box_text_new();

    gtk_combo_box_text_append_text(
        GTK_COMBO_BOX_TEXT(settings_scoring),
        "Term Frequency"
    );

    gtk_combo_box_text_append_text(
        GTK_COMBO_BOX_TEXT(settings_scoring),
        "TF-IDF"
    );

    gtk_combo_box_set_active(
        GTK_COMBO_BOX(settings_scoring),
        scoring_mode - 1
    );

    gtk_box_pack_start(
        GTK_BOX(row), settings_scoring, FALSE, FALSE, 5
    );
    gtk_box_pack_start(
        GTK_BOX(page_content), row, FALSE, FALSE, 8
    );

    /* Stopword setting */
    settings_stopwords = gtk_check_button_new_with_label(
        "Remove stopwords from documents and searches"
    );

    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(settings_stopwords),
        use_stopwords
    );

    gtk_box_pack_start(
        GTK_BOX(page_content),
        settings_stopwords,
        FALSE, FALSE, 8
    );

    /* Apply button */
    apply_button = make_button(
        "Apply Settings",
        G_CALLBACK(on_apply_settings_clicked)
    );

    gtk_box_pack_start(
        GTK_BOX(page_content),
        apply_button,
        FALSE, FALSE, 10
    );

    settings_status = gtk_label_new(
        "Change your preferences and click Apply Settings."
    );

    gtk_label_set_xalign(GTK_LABEL(settings_status), 0.0);

    gtk_box_pack_start(
        GTK_BOX(page_content),
        settings_status,
        FALSE, FALSE, 5
    );
}
 else {

    // Handle an unexpected page name.
    GtkWidget *panel = make_panel();

    GtkWidget *note =
        make_label("Page not found.", "body-copy");

    gtk_box_pack_start(
        GTK_BOX(panel), note, FALSE, FALSE, 0
    );

    gtk_box_pack_start(
        GTK_BOX(page_content), panel, TRUE, TRUE, 8
    );
}

    // Display the newly created page.
    gtk_widget_show_all(page_content);
}

// Creates the vertical workspace container for the page components 
GtkWidget *pages_create(void) {
  workspace = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
  gtk_container_set_border_width(GTK_CONTAINER(workspace),34);

// Creates the vertical workspace container for the page components 
  page_tag = gtk_label_new("Home");
  gtk_box_pack_start(GTK_BOX(workspace), page_tag, FALSE, FALSE, 0);
  page_title = gtk_label_new("Document Retrieval");
  gtk_label_set_xalign(GTK_LABEL(page_title), 0.0f);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_title), "page-title");
  gtk_widget_set_halign(page_tag, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_tag), "mono");
  gtk_box_pack_start(GTK_BOX(workspace), page_title, FALSE, FALSE, 0);

// Creates the descriptive text displayed below the page heading 
  page_description = gtk_label_new("A workspace for document indexing, search and information retrieval.");
  gtk_label_set_xalign(GTK_LABEL(page_description), 0.0f);
  gtk_label_set_line_wrap(GTK_LABEL(page_description), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_description), "body-copy");
  gtk_box_pack_start(GTK_BOX(workspace), page_description, FALSE, FALSE, 0);

// Adds a horizontal separtor btw the page intro and workspace 
  GtkWidget *rule = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(workspace), rule, FALSE, FALSE, 4);
          
// Container for page-specific controls and results
page_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
gtk_box_pack_start(GTK_BOX(workspace), page_content, TRUE, TRUE, 8);
          

 
// Sets Home as default page when app launches initially
  pages_show_page("Home");
  return workspace; // completed work is returned to main app window 
}
  #ifndef SIDEBAR_H
#define SIDEBAR_H


// function that gets called when a sidebar button is clicked


// builds the sidebar and returns it
GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data);

#endif


// the pages in the sidebar and their icons

static const char *PAGES[] = {
"Home", "Search", "Documents", "Index", "Statistics", "Evaluation", "Settings" 
};

static const char *ICONS[] = {
    "go-home-symbolic", "edit-find-symbolic", "folder-documents-symbolic", "view-list-symbolic", "x-office-spreadsheet-symbolic", "emblem-ok-symbolic", "emblem-system-symbolic"
};

// saved once in sidebar_create(), used by every button click
static PageNavigateFunc on_navigate = NULL;
static gpointer navigate_data = NULL;

// the button of the page currently shown 
static GtkWidget *active_button = NULL;

static void on_nav_clicked(GtkButton *button, gpointer user_data) {
    const char *page = user_data;  // page name given to g_signal_connect

    // move the highlight from the old button to this one
    if (active_button != NULL) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(active_button), "active");
    }
    active_button = GTK_WIDGET(button);
    gtk_style_context_add_class(gtk_widget_get_style_context(active_button), "active");


    // tell main.c which page was chosen
    if (on_navigate != NULL){
    on_navigate(page, navigate_data);
    }
    
}


GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data) {
    on_navigate = navigate;
    navigate_data = user_data;

    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_size_request(sidebar, 232, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(sidebar), "sidebar");

    gtk_box_pack_start(GTK_BOX(sidebar), make_label("Document\nRetrieval System","brand"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sidebar), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 14);
    gtk_box_pack_start(GTK_BOX(sidebar), make_label("WORKSPACE", "sidebar-section"), FALSE, FALSE, 0);

    // one button per page: an icon and a label side by side
    for (int i = 0; i < 7; i++) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_icon_name(ICONS[i], GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), gtk_label_new(PAGES[i]), FALSE, FALSE, 0);

        GtkWidget *button = gtk_button_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "nav-button");
        gtk_container_add(GTK_CONTAINER(button), row);

        // the page name is passed straight to the click handler
        g_signal_connect(button, "clicked", G_CALLBACK(on_nav_clicked), (gpointer)PAGES[i]);

        gtk_box_pack_start(GTK_BOX(sidebar), button, FALSE, FALSE, 0);

        // start with "Home" highlighted
        if (i == 0) {
            active_button = button;
            gtk_style_context_add_class(gtk_widget_get_style_context(button), "active");
        }
        
    }
    return sidebar;
    
}
#ifndef STYLES_H
#define STYLES_H


// installs the application's shared GTK stylesheet
void styles_apply(GtkWidget *window);

#endif


// style of the user interface

static const char APP_CSS[] = 

"@define-color bg #F7F8FA;"
"@define-color surface #FFFFFF;"
"@define-color sidebar_bg #EEF0F3;"
"@define-color line #E3E6EA;"
"@define-color line_strong #D2D7DE;"
"@define-color text #1F2328;"
"@define-color text_muted #5F6670;"
"@define-color accent #1F6E8C;"
"@define-color accent_dark #185770;"
"@define-color accent_tint #E1EEF4;"

// base
"window { background-color: @bg; color: @text;"  
"   font-family: Inter, 'Segoe UI', Cantarell, sans-serif; font-size: 13px; }"
"separator { background-color: @line; min-height: 1px; min-width: 1px; }"

// sidebar
".sidebar { background-color: @sidebar_bg; border-right: 1px solid @line; padding: 22px 12px 16px 12px; }"
".brand { font-family: 'Source Serif 4', Georgia, serif; font-size: 18px; font-weight: 600; margin: 0 8px; }"
".sidebar-section { font-family: 'IBM Plex Mono', monospace; font-size: 10px; letter-spacing: 1px;"
"   color: @text_muted; margin: 0 12px 6px 12px; }"

// sidebar button
".nav-button { background-color: transparent; background-image: none; box-shadow: none; text-shadow: none;"
"   border: 1px solid transparent; border-radius: 8px; padding: 9px 12px;"
"   color: #343A42; font-weight: 500; font-size: 14px; }"
".nav-button image { color: #4B535E; -gtk-icon-style: symbolic; }"
".nav-button:hover { background-color: #E3E6EB; }"
".nav-button.active { background-color: @accent; border-color: @accent; color: #FFFFFF; font-weight: 600; }"
".nav-button.active image { color: #FFFFFF; }"
".nav-button.active:hover { background-color: @accent_dark; }"

// page text
".page-title { font-family: 'Source Serif 4', Georgia, serif; font-size: 30px; font-weight: 600; }"
".section-title { font-family: 'Source Serif 4', Georgia, serif; font-size: 20px; font-weight: 600; }"
".body-copy { font-size: 13px; color: @text_muted; }"
".muted { color: @text_muted; }"
".mono { font-family: 'IBM Plex Mono', monospace; font-size: 11px; letter-spacing: 1px; color: @text_muted;}"


// panels
".panel { background-color: @surface; border: 1px solid @line; border-radius: 12px;"
"  padding: 18px 22px; }"

// main buttons
".search-button { background-color: @accent; background-image: none; box-shadow: none; text-shadow: none;"
"   border: 1px solid @accent_dark; border-radius: 9px; padding: 9px 20px; font-weight: 600; }"
".search-button:hover { background-color: @accent_dark; }"
".search-button label { color: #FFFFFF; }"

// search boxes
"entry { background-color: @surface; background-image: none; color: @text;"
"   border: 1px solid @line_strong; border-radius: 9px; box-shadow: none; padding: 8px 12px; "
"   min-height: 24px; }"
"entry:focus { border-color: @accent; box-shadow: inset 0 0 0 1px @accent; }"

// selected rows in lists and tables
"treeview.view:selected, row:selected { background-color: @accent_tint; color: @text; }";

void styles_apply(GtkWidget *window) {
    GtkCssProvider *provider = gtk_css_provider_new();

    // load the CSS. if a line is wrong, GTK prints a warning, skips that line and keeps the rest
    gtk_css_provider_load_from_data(provider, APP_CSS, -1, NULL);

    // apply it to every window of the app
    gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(window), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // the screen keeps its own copy
    g_object_unref(provider);
}

