#include <stdio.h>

static void run_menu(void)  {
  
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
        printf("11. Retreival quality evaluation (P@K, R@K, MRR)\n");
        printf("12. Compare hash table vs linked-list index\n");
        printf("0. Exit\n");
        printf("=====================\n");

        choice = read_int("Enter your choice: ", 0, 12, 0);

        switch(choice) {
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

    } while(choice != 0);
}

int main(void) {

    run_menu();

    free_collection();

    return 0;
}
