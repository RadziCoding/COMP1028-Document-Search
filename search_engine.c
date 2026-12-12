#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <dirent.h>
#include <stdint.h>

#define HASH_SIZE 20011
#define MAX_WORD 64
#define MAX_QUERY_TERMS 32
#define NAME_LEN 256
#define PATH_LEN 1024
#define LINE_LEN 1024


/* One node in a term's posting list */
typedef struct Posting {
    int doc_id;
    int freq;
    struct Posting *next;
} Posting;

/* One unique term in the index */
typedef struct Term {
    char *word;
    int doc_freq;
    Posting *head, *tail;
    struct Term *next;
} Term;

/* Metadata for one document */
typedef struct {
    int id;
    char filename[NAME_LEN];
    char path[PATH_LEN];
    long total_terms;
    long unique_terms;
} Document;

typedef struct {
    Document *docs;
    int count, capacity;
    char folder[512];
} Collection;

typedef struct {
    Term *buckets[HASH_SIZE];
    long unique_terms;
    long total_postings;
    long total_terms;
} Index;

typedef struct {
    int doc_id;
    double score;
    uint64_t mask;
} Result;


/* Global state */
static Collection collection;
static Index g_index;
static int index_built = 0;
static int use_stopwords = 1;
static int scoring_mode = 1;
static int max_search_results = 10;
static int last_scoring_mode = 1;
static int last_max_results = 10;

/* Last search kept for save_report */
static char last_query[LINE_LEN] = "";
static char last_terms[MAX_QUERY_TERMS][MAX_WORD];
static int last_nterms = 0;
static Result *last_results = NULL;
static int last_count = 0;


static const char *STOPWORDS[] = {
    "a", "an", "and", "are", "as", "at", "be", "by",
    "for", "from", "has", "he", "in", "is", "it",
    "its", "of", "on", "that", "the", "to", "was",
    "were", "will", "with", NULL
};

/* Display index statistics */

static void write_index_stats(FILE *out) {

    if (!index_built) {
        fprintf(out, "Index not built yet.\n");
        return;
    }
    fprintf(out, "Total terms: %ld\n", g_index.total_terms);
    fprintf(out, "Unique terms: %ld\n", g_index.unique_terms);
    fprintf(out, "Posting entries: %ld\n", g_index.total_postings);

    if(g_index.unique_terms > 0) {
        fprintf(out, "Average postings per term: %.2f\n", (double)g_index.total_postings / (double) g_index.unique_terms);
    }
}


/* Analyses the document collection and writes average over the whole collection */
static void write_collection_analysis(FILE *out) {
    
    fprintf(out, "\n=== Collection analysis ===\n");

        long total_terms = 0;
        long total_unique = 0;
        int largest = 0;

        for (int i = 0; i < collection.count; i++) {
            total_terms += collection.docs[i].total_terms;
            total_unique += collection.docs[i].unique_terms;

            if (collection.docs[i].total_terms > collection.docs[largest].total_terms){
                largest = i;
            }
        }

        if (total_terms == 0) {
            fprintf(out, "Largest document: all documents are empty.\n");
        } else {
            fprintf(out, "Largest document: %s (%ld terms)\n", collection.docs[largest].filename, collection.docs[largest].total_terms);
        }
        fprintf(out, "Average terms per document: %.2f\n", (double)total_terms / collection.count);
        fprintf(out, "Average unique terms per document: %.2f\n", (double)total_unique / collection.count);
        if (total_terms > 0){
            double density = 100.0 * total_unique / total_terms;

            fprintf(out, "Vocabulary density: %.2f%%\n", density);
        }
    }


/* Display document information */
static void write_doc_table(FILE *out, int all_docs) {
    fprintf(out, "\n%-5s %-30s %-12s %s\n","ID","File","Total terms","Unique terms");
    fprintf(out, "-----------------------------------------------------------------------------------------------------\n");
     int limit = collection.count;
     if (!all_docs && limit > 20) {
         limit = 20;
     } //all docs = 0, display upto 20; all docs = 1 then all documents

     for (int i = 0; i < limit; i++){ 
            fprintf(out, "%-5d %-30.30s %-12ld %ld\n", collection.docs[i].id, 
                collection.docs[i].filename,collection.docs[i].total_terms,collection.docs[i].unique_terms);
            
        
    }
      if (limit < collection.count){
                fprintf(out,"...(%d more; full list is in the saved report)\n", collection.count - limit);
            }
}
/* Write all statistics to the screen to the or to the file  */
static void write_stats(FILE *out, int all_docs){
  fprintf(out, "\n=== Collection statistics ===\n");
  fprintf(out, "Folder: %s\n", collection.folder);
  fprintf(out, "Documents: %d\n", collection.count);
  fprintf(out, "Stopwords: %s\n", use_stopwords ? "removed" : "kept");

  write_index_stats(out);
  write_doc_table(out, all_docs);
    if (index_built && collection.count > 0){
  write_collection_analysis(out);
    } 
}

//checks if documents have been uploaded; calls write_stats
static void show_statistics(void){
if (collection.count == 0){//display all or set limits on docs
    printf("\nLoad a collection first.\n");
    return;
}
write_stats(stdout,0);//where to diplay the output
}
//Print the query words a document matched
static void print_matched_terms(FILE *out, char terms[][MAX_WORD], int nterms, uint64_t mask) {
    
    int first = 1;
    
    for (int i = 0; i < nterms; i++) {
        
      if (mask & (UINT64_C(1) << i)){
          
        if(!first) {
            fprintf(out, ",");
        }
          
        fprintf(out, "%s", terms[i]);
        first = 0;
     }
  }
}
 // Print the results as a table 
static void print_results(FILE *out, char terms[][MAX_WORD], int nterms, Result *results, int count, int max_show) {

    if (count <= 0) {
         fprintf(out, "No documents matched your query.\n");
          return;
    }

    int num_to_show = count;

    if (count > max_show){
        num_to_show = max_show;
    }
    fprintf(out, "%d matching document(s). \nShowing top %d:\n\n", count, num_to_show);

    fprintf(out, "%-5s %-30s %-10s %s\n", "Rank", "File", "Score", "Matched terms");
    fprintf(out, "-----------------------------------------------------------------------------------------------------\n");

    for (int rank = 0; rank < num_to_show; rank++){

        Result result = results[rank];

        const char *filename = collection.docs[result.doc_id].filename;

        fprintf(out, "%-5d %-30.30s %-10.2f ", rank + 1, filename, result.score);

        print_matched_terms(out, terms, nterms, result.mask);

        print_matched_terms(out, terms, nterms, result.mask);

        fprintf(out, "\n");
    }
}

// Save statistics and the last search to the report.txt
static void save_report(void){

    if (collection.count == 0){
        printf("Load a collection first.\n");
        return;
    }

    FILE *f = fopen("report.txt","w"); //return valid file poinet if opens
    
    if (f == NULL){ //returns NULL if fails
        printf("Cannot write report.txt.\n");
        return;
    } 
    
    time_t now = time(NULL); //gets current time

    fprintf(f,"COMP1028 Search Engine Report\nGenerated: %s\n",ctime(&now));//converts to readable time and date

    write_stats(f,1); // 1 because we need all docs and not only 20 docs
    
    fprintf(f,"\n=== Last search ===\n");

    if (last_query[0] == '\0'){ //null terminator: if True last_query is empty

        fprintf(f,"(no search performed yet)\n");
    }

    else{
        fprintf(f, "Query: %s\n", last_query);
        
        fprintf(f, "Scoring: %s\n", last_scoring_mode == 2 ? "TF-IDF" : "term frequency");
        
        print_results(f, last_terms, last_nterms,last_results, last_count, last_max_results);
    }
    
    //checks for writing error.
    if (ferror(f)){
        printf("An error occured while writing the report.\n");
        fclose(f); // closes the opened the file. 
        return;  
    } //because error can occur when buffered search is there.
    
    if (fclose(f) != 0){
        printf("Warning: report may not have been saved completely.\n");
        return;
    }
    
    printf("Saved to report.txt\n");
}
// Save the index to index.dat
static void save_index(void) {
    if (!index_built) /*if index is 0 there is nothing to save*/ {
    printf("Nothing to save: build the index first.\n");
    return;
}

FILE *f = fopen("index.dat", "w");

if (f == NULL) {
    printf("Cannot write index.dat.\n");
    return;
}

    //Header
fprintf(f, "COMP1028IDX 1\n");
    fprintf(f, "STOPWORDS %d\n", use_stopwords);
    fprintf(f, "DOCS %d\n", collection.count);

        //Save document metadata; one line per doc
for (int i = 0; i < collection.count; i++) {
    fprintf(f, "%d\t%ld\t%ld\t%s\t%s\n",
            collection.docs[i].id,
            collection.docs[i].total_terms,
            collection.docs[i].unique_terms,
            collection.docs[i].filename,
            collection.docs[i].path);
}
//Save the number of unique terms
fprintf(f, "TERMS %ld\n", g_index.unique_terms);

//save every term and its posting list
for (int b = 0; b < HASH_SIZE; b++){
    
    for(Term *t = g_index.buckets[b]; t != NULL; t = t->next){
        
        fprintf(f, "%s %d", t->word, t->doc_freq);

        for(Posting *p = t->head; p !=NULL; p = p->next){
            fprintf(f, " %d:%d", p->doc_id, p->freq);
        }
        fprintf(f, "\n");
    }
}

//Check for write error & detects file writing

if (ferror(f)) {
    printf("An error occurred while saving the index.\n");
    fclose(f);
    return;
}

if (fclose(f) != 0) {
    printf("Warning: index may not have been saved completely.\n");
    return;
}

printf("Index saved to index.dat\n");
}
//CHECK Compatibilty with load_index (sofea's part)
