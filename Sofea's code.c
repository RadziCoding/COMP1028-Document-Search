// My part: memory cleanup
// sys/stat.h for stat() and S_ISREG() functions
#include <sys/stat.h>

static void free_index(void);
static void clear_last_results(void);
static void build_index(void);

//-----MEMORY CLEANUP-----
// free the whole index: every word, its list of documents, and the word itself

static void free_index_struct(Index *ix) {
    for (int b = 0; b < HASH_SIZE; b++) {
        Term *term = ix->buckets[b];
        while (term != NULL) {
            Posting *posting = term->head; // free the posting list of this word
            while (posting != NULL) {
                Posting *next_posting = posting->next; // Remember the next node before freeing this one
                free(posting); // memory must not be touched after free()
                posting = next_posting;
            }
            Term *next_term = term->next; // free the word and the term itself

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

//free the global index and mark it as "not built"
static void free_index(void) {
    free_index_struct(&g_index);
    index_built = 0;
}

// forget the results of last search
static void clear_last_results(void) {
    free(last_results);
    last_results = NULL;
    last_count = 0;
    last_nterms = 0;
    last_query[0] = '\0';
}

// free the collection of documents, the index and the last search results
static void free_collection(void) {
    free_index();
    clear_last_results();
    free(collection.docs); 
    collection.docs = NULL;
    collection.count = collection.capacity = 0;
    collection.folder[0] = '\0'; // clear the folder name
}

//-----LOADING AND BUILDING-----
// sort file names the way a person would: 1, 2, 10 (not 1, 10, 2)
static int cmp_docs_by_name(const void *a, const void *b) {
    const char *x = ((const Document *)a)->filename;
    const char *y = ((const Document *)b)->filename;
    const char *s = x;
    const char *t = y;

    while (*s != '\0' && *t != '\0') {
        if (isdigit((unsigned char)*s) && isdigit((unsigned char)*t)) {
            // both are at a number: skip leading zeros, then compare the numbers
            while (*s == '0') s++; // ignore leading zeros
            while (*t == '0') t++;
            
            const char *s_start = s, *t_start = t;
            while (isdigit((unsigned char)*s)) s++;
            while (isdigit((unsigned char)*t)) t++;
            
            int len_s = (int)(s - s_start);
            int len_t = (int)(t - t_start);

            // the number with more digit is bigger
            if (len_s != len_t) {
                return (len_s < len_t) ? -1 : 1;  
            }

            //same number of digits: compare digit by digit
            int result = strncmp(s_start, t_start, (size_t)len_s);
            if (result != 0) {
                return result;
            }
        }   else {
            // ordinary characters: compare them directly
            if ((unsigned char)*s != (unsigned char)*t) {
                return ((unsigned char)*s < (unsigned char)*t) ? -1 : 1;
            }
            s++;
            t++;
        }
    }
    
    // one name ended first: the shorter one comes first
    if (*s == '\0' && *t != '\0') {
        return -1;
    }
    if (*s != '\0' && *t == '\0') {
        return 1;
    }
    return strcmp(x, y); // still equal? use strcmp
}

// remove trailing spaces and slashes from a folder path 
static void clean_folder_path(char *folder) {
    size_t len = strlen(folder);

    while (len > 0 && isspace((unsigned char)folder[len - 1])) {
        folder[len - 1] = '\0';
        len--;
    }

    while (len > 1 && (folder[len - 1] == '/' || folder[len - 1] == '\\')) {
        // keep the slash in a drive root like "C:\"
        if (len == 3 && isalpha((unsigned char)folder[0]) && folder[1] == ':') {
            break;
        }
        folder[len - 1] = '\0';
        len--;
    }
}

// make the docs array bigger if it's full 
// returns 1 if success, 0 if out of memory (old array is kept)
static int grow_docs(Document **docs, int *capacity) {
    int new_capacity;

    if (*capacity == 0) {
        new_capacity = 64; // start with 64 for the first time
    } else {
        new_capacity = *capacity * 2; // double it
    }

    Document *bigger = realloc(*docs, (size_t)new_capacity * sizeof **docs);
    if (bigger == NULL) {
        return 0;
    }

    *docs = bigger;
    *capacity = new_capacity;
    return 1;
}

//list the .txt filed in a folder into a new array of documents
static int find_txt_files(const char *folder, Document **out_docs, int *out_count) {
    DIR *d = opendir(folder);
    if (!d) {
        printf("Cannot open folder '%s'.\n", folder);
        return 0;
    }

    //Collect the files in a temporary list
    Document *docs = NULL;
    int count = 0;
    int capacity = 0;
    int skip_long = 0;
    int skip_notfile = 0;
    struct dirent *e;

    while ((e = readdir(d)) != NULL) {
        if (!has_txt_extension(e->d_name)) continue; // not a .txt name
        if (strlen(e->d_name) >= NAME_LEN) { // name too long
            skip_long++;
            continue;
        }

        char path[PATH_LEN];
        snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
        
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) { // not a regular file
            skip_notfile++;
            continue;
        }  

        // if the array is full, double it
        if (count >= capacity && !grow_docs(&docs, &capacity)) {
            printf(" Out of memory.\n");
            free(docs);
            closedir(d);
            return 0;
        }

        Document *doc = &docs[count++];
        memset(doc, 0, sizeof *doc);
        snprintf(doc->filename, sizeof doc->filename, "%s", e->d_name);
        snprintf(doc->path, sizeof doc->path, "%s", path);

    }

        closedir(d);

        if (skip_long) {
                printf("Warning: %d file(s) skipped because the name is too long.\n", skip_long);
        } 
        if (skip_notfile) {
            printf("Warning: %d file(s) skipped because they are not regular files.\n", skip_notfile);
        }

        *out_docs = docs;
        *out_count = count;
        return 1;
}

/* ask for a folder, find all real files with .txt extension, sort them and give them IDs
   the old documents are only replaced if the new folder loads successfully */
static void load_collection(void) {
    char folder[512];
    if (!read_line("\nEnter folder path containing .txt files: ", folder, sizeof folder)){
        return;
    }
    
    //remove unnecessary trailing spaces and slashes
    //example: "C:\Users\Documents\MyFolder\  " becomes "C:\Users\Documents\MyFolder"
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
        printf(" No .txt files found in '%s'.\n", folder);
        if (collection.count > 0) {
            printf("Previous collection kept.\n");
        }
        free(docs);
        return;
    }
    
    //sort the files and assign IDs 
    qsort(docs, (size_t)count, sizeof *docs, cmp_docs_by_name);
    for (int i = 0; i < count; i++) {
        docs[i].id = i;
    }

    // loading successful, replace the old collection
    free_collection();
    collection.docs = docs;
    collection.count = count;
    collection.capacity = count;
    snprintf(collection.folder, sizeof collection.folder, "%s", folder);

    printf("Found %d .txt document(s) in '%s'.\n", count, folder);
    printf("\nNow choose 'Build Index'.\n");
}

static int index_document(Document *doc, long *raw_words, size_t *word_bytes) {
    doc->total_terms = 0;
    doc->unique_terms = 0;

    char *text = read_file(doc->path, NULL);
    if (text == NULL) {
        return -1;
    }
    const char *p = text;
    char tok[MAX_WORD];

    while (next_token(&p, tok)) {
        (*raw_words)++; // count every word including stopwords
        
        if (use_stopwords && is_stopword(tok)) {
                continue;
        }

        int created = 0;
            Term *t = find_or_create_term(tok, &created);
            int r = t ? add_occurrence(t, doc->id) : -1;
        
            if (r < 0) {
                free(text);
                return 0; //out of memory
            }
            if (created) {
                *word_bytes += strlen(tok) + 1; //+1 for null terminator
            }
            if (r == 1) {
                doc->unique_terms++;
            }

            doc->total_terms++;
            g_index.total_terms++;
    }
    free(text);
    return 1;
    
}


// build the index from the loaded collection of documents
static void build_index(void){
    if(collection.count == 0){
        printf("\nLoad a collection first.\n");
        return;
    }
    
    free_index(); // start with empty index
    clear_last_results(); // old search results are no longer valid
    
    clock_t t0 = clock(); // start the timer
    int skipped = 0;
    int empty = 0;
    long raw_words = 0;
    size_t word_bytes = 0; // for the memory usage report
    
    for (int i = 0; i < collection.count; i++){
        Document *doc = &collection.docs[i];
        int result = index_document(doc, &raw_words, &word_bytes);

        if (result == 0) {
            printf("Out of memory while indexing '%s'. Index discarded.\n", doc->filename);
            free_index();
            return;
        }
        if (result < 0) {
            printf("Warning: cannot read '%s' - skipped.\n", doc->filename);
            skipped++;
        } else if (doc->total_terms == 0) {
            printf("Warning: '%s' is empty (no indexable terms).\n", doc->filename);
            empty ++;
        }
    }
    
    index_built = 1;
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    double mem_kb = ((double)sizeof g_index.buckets + (double)g_index.unique_terms * sizeof(Term) + (double)word_bytes + (double)g_index.total_postings * sizeof(Posting)) / 1024.0;
    
    printf("\nIndex built in %.4f s\n", secs);
    printf("\nDocuments  : %d (%d skipped, %d empty)\n", collection.count, skipped, empty);
    printf("Total terms: %ld\n", g_index.total_terms);
    printf("Unique terms: %ld\n", g_index.unique_terms);
    printf("Postings   : %ld\n", g_index.total_postings);
    printf("Memory used: %.2f KB\n", mem_kb);

    //warn if the collection is smaller
    validate_collection(collection.count, raw_words);
}

// cocunt the documents whose file can no longer be opened (used by load index and benchmark)
static int count_unreadable_docs(void) {
    int unreadable = 0;

    for (int i = 0; i < collection.count; i++) {
        FILE *f = fopen(collection.docs[i].path, "rb");
        if (f == NULL) {
            unreadable++;
        } else {
            fclose(f);
        }
    }
    return unreadable;
}
