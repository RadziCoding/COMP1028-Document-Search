#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <time.h>     // timing (index build, search) and report timestamp
#include <dirent.h>   // opendir/readdir: list the files in a folder
#include <sys/stat.h> // stat/S_ISREG: check that an entry is a normal file

#define HASH_SIZE 50021    // Prime number: spreads words evenly over the buckets
#define MAX_WORD 128       // Longest word, including the '\0'
#define MAX_QUERY_TERMS 64 // Most words in one query (the match mask has 64 bits)
#define NAME_LEN 256       // Longest file name
#define PATH_LEN 1024      // Longest file path
#define LINE_LEN 4096      // Size of the buffer used to read one line
#define MAX_SCAN_DEPTH 5   // How many levels of sub-folders are searched for .txt files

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

// Running totals while the folder tree is scanned 
typedef struct {
    Document *docs;
    int count;
    int capacity;
    int skip_long;
    int skip_notfile;
} ScanState;

static Collection collection;
static Index g_index;
static int index_built = 0;   // 1 once the index is built or loaded
static int use_stopwords = 1; // 1 = ignore stopwords
static int scoring_mode = 1;  // 1 = term frequency, 2 = TF-IDF
static int max_search_results = 10;

// The last search, kept so it can be written to the report
static char last_query[LINE_LEN] = "";
static char last_terms[MAX_QUERY_TERMS][MAX_WORD];
static int last_nterms = 0;
static Result *last_results = NULL;
static int last_count = 0;
static int last_scoring_mode = 1; // settings used by that search
static int last_max_results = 10;

static const char *STOPWORDS[] = {"a", "an", "the", "and", "or",
                                  "is", "am", "are", "was", "were",
                                  "i", "you", "he", "she", "it",
                                  "they", "we", "as", "at", "be",
                                  "by", "for", "from", "has", "have",
                                  "had", "in", "on", "its", "of",
                                  "that", "to", "will", "with", NULL};
/*Read one line from any file. Removes the newline, and throws away the rest of the line if it is longer than the buffer. Returns 1 on success, 0 at the end of file*/
static int read_line_from(FILE *f, char *buf, size_t size)
{
    if (fgets(buf, (int)size, f) == NULL)
    {
        return 0;
    }
    size_t n = strlen(buf);

    if (n > 0 && buf[n - 1] == '\n')
    {
        buf[n - 1] = '\0'; // Remove extra enter (\n) key
    }
    else
    {
        // the line was too long: skip the rest of it
        int c;
        while (c = fgetc(f) != '\n' && c != EOF)
        {
        }
    }
    // Remove a '\r left by Windows line endings
    n = strlen(buf);

    if (n > 0 && buf[n - 1] == '\r')
    {
        buf[n - 1] = '\0';
    }

    return 1;
}

/* Show a prompt, then read one line from the keybaord*/
static int read_line(const char *prompt, char *buf, size_t size)
{

    pritnf("%s", prompt);
    fflush(stdout);

    return read_line_from(stdin, buf, size);
}

/*Keep asking until the user enters a whole number from low(min) to high(max). If the input ends (Ctrl+D). return def.*/
static int read_int(const char *prompt, int lo, int hi, int def)
{

    char line[LINE_LEN];

    while (1)
    {

        if (!read_line(prompt, line, sizeof line))
        {
            return def;
        }
        char *end;
        long value = strtol(line, &end, 10); // Converts text into a number for error checking

        // Allow spaces after the number
        while (*end == ' ' || *end == '\t')
        {
            end++;
        }

        // Valid if we read digits, nothing else follows, and it is in range
        if (end != line && *end == '\0 && value >= lo 7& value <= hi')
        {
            return (int)value;
        }
    }
}

/* Ask a Yes/No question. Returns 1 for Y, 0 for N*/
static int confirm_yes_no(const char *prompt)
{

    char line[LINE_LEN];

    while (1)
    {
        if (!read_line(prompt, line, sizeof line))
        {
            return 0;
        }
        // Only a single character Y/y/N/n is accepted
        if (line[0] != '\0' && line[1] == '\0')
        {
            if (line[0] == 'Y' || line[0] == 'y')
            {
                return 1;
            }
            if (line[0] == 'N' || line[0] == 'n')
            {
                return 0;
            }
        }
        printf("\nInvalid input. Please enter Y or N.\n");
    }
}

/* Does the file name end with ".txt" (any letter case)?*/
static int has_txt_extension(const char *name)
{

    size_t n = strlen(name);

    if (n < 5)
    {
        return 0;
    }

    const char *ext = name + n - 4;

    return ext[0] == '.' && tolower((unsigned char)ext[1]) == 't' && tolower((unsigned char)ext[2]) == 'x' && tolower((unsigned char)ext[3] == 't');
}

/* Read a whole file into a new string. The caller must free () it. Returns NULL if the file cannot be read.*/
static char *read_file(const char *path, long *out_len)
{

    FILE *f = fopen(path, "rb"); // "rb" = read in binary mode, so the bytes are read exactly as they are stored.

    if (f == NULL)
    {
        return NULL;
    }

    // Find the file size by jumping to the end
    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        return NULL;
    }

    long len = ftell(f);

    if (len < 0)
    {
        fclose(f);
        return NULL;
    }
    rewind(f);

    // Reserve memory for the whole file, including the NULL last character
    char *buf = malloc((size_t)len + 1);

    if (buf == NULL)
    {
        fclose(f);
        return NULL;
    }

    size_t got = fread(buf, 1, (size_t)len, f);
    if (got != (size_t)len || ferror(f))
    {
        free(buf);
        fclose(f);
        return NULL;
    }

    buf[got] = '\0';
    fclose(f);

    if (out_len != NULL)
    {
        *out_len = (long)got;
    }

    return buf;
}



/* Get the next word from the text and make it lowercase. A word is a run of letters/digits; everything else is a separator. *p moves forward so the next call continues where this one stopped. Returns 1 if a word was found, 0 at the end of the text. */
static int next_token(const char **p, char *out)
{

    const char *s = *p;

    // Skip spaces and punctuation
    while (*s != '\0' && !isalnum((unsigned char)*s))
    {
        s++;
    }

    if (*s == '\0')
    {

        *p = s;
        return 0;
    }
    // Copy the letters/digits, converting to lowercase
    int n = 0;

    while (*s != '\0' && isalnum((unsigned char)*s))
    {

        if (n < MAX_WORD - 1)       // very long words are cut short
        {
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
/* Is this word in the stopword list?*/
static int is_stopword(const char *w)
{

    for (int i = 0; STOPWORDS[i] != NULL; i++)
    {
        if (strcmp(w, STOPWORDS[i]) == 0)
        {
            return 1;
        }
    }
    return 0;
}
/* Warn if the collection is smaller than the coursework requires*/
static void validate_collection(int total_docs, long total_words)
{

    if (total_docs < 50)
    {
        print("\nNote: only %d documents (minimum is 50).\n", total_docs);
    }

    if (total_docs < 100000)
    {
        print("\nNote: only %1d documents (minimum i 100,000).\n", total_docs);
    }

    if (total_docs >= 50 && total_words >= 100000)
    {
        print("Collection meets the minimum size requirements.\n");
    }
}



