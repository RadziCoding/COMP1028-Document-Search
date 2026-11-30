#include <stdio.h>
//Global variables:
static int max_search_results = 10;
static int scoring_mode = 1;
static int use_stopwords = 1;
//Function declarations:
void settings();
void change_results();
void change_scoring_mode();

int main(){
    
    settings(); 
}

void settings(){
    int settingOption;
    do{
        printf("====Settings====\n");
        printf("1. Change number of results shown\n");
        printf("2. Change scoring mode\n");
        printf("3. Remove stopwords\n");
        printf("4. Return to main menu\n");
        printf("Please enter an option (1-4):");
        scanf("%d", &settingOption);
        switch(settingOption){
            case 1:
                change_results();
                break;
            case 2:
                change_scoring_mode();
                break;
            case 3:
                //remove_stopwords();
                printf("Remove stopwords\n");
                break;
            case 4:
                printf("Returning to main menu....");
                return;
            default:
                printf("Invalid option. Please select an option from 1-4.\n");
        }
    }while(settingOption != 4);
}

void change_results(){
    int new_max_results;
    int resultOption;//this stores the option number of first prompt.
    char confirmSetting;// this is to confirm whether to proceed with the change
    do{
        printf("Current number of results to be shown: %d\n", max_search_results);
        printf("1. Proceed to change\n");
        printf("2. Return back to settings\n");
        printf("Please enter an option: ");
        scanf("%d", &resultOption);
        switch(resultOption){
            case 2:
                printf("Returning back to settings....\n");
                return;
            case 1:
                printf("Enter new number of results to be displayed:");
                scanf("%d", &new_max_results);
                do{
                    printf("Confirm? (Y/N):");
                    scanf(" %c", &confirmSetting);
                    switch(confirmSetting){
                        case 'Y':
                            max_search_results = new_max_results;
                            printf("Settings updated.\n");
                            break;
                        case 'N':
                            break;
                        default:
                            printf("Invalid option. Please choose either Y or N.\n");
                            break;
                    }   
                }while (confirmSetting != 'N' && confirmSetting != 'Y');
                break;
            default:
            printf("Invalid option.\n");
        }
    }while(resultOption != 2);
}




void change_scoring_mode(){
    char confirmSwitch;
    int switchOption;
    do{
        if(scoring_mode == 1){
            printf("Current scoring mode: Simple raw term frequency\n");
        }
        else{
            printf("Current scoring mode: Term Frequency-Inverse Document Frequency (TF-IDF)\n");
        }
        printf("1. Switch modes\n");
        printf("2. Return back to settings\n");
        printf("Please select an option:");
        scanf("%d", &switchOption);
        switch(switchOption){
            case 1:
                if(scoring_mode == 1){
                    printf("This will switch the scoring mode to: Term Frequency-Inverse Document Frequency (TF-IDF).\n");
                }
                else{
                    printf("This will switch the scoring mode to: Simple raw term frequency.\n");
                }
                do{
                    printf("Do you confirm? (Y/N):");
                    scanf(" %c", &confirmSwitch);
                    switch(confirmSwitch){
                        case 'Y':
                            switch(scoring_mode){
                                case 1:
                                    scoring_mode = 2;
                                    printf("Scoring mode successfully changed!\n");
                                    break;
                                case 2:
                                    scoring_mode = 1;
                                    printf("Scoring mode successfully changed!\n");
                                    break;
                            }
                            break;
                        case 'N':
                            printf("No changes applied.\n");
                            break;
                        default:
                            printf("Invalid input. Please enter \'Y\' to proceed or \'N\' to decline.\n");
                    }
                }while(confirmSwitch != 'N' && confirmSwitch != 'Y');
                break;
            case 2:
                printf("Returning back to settings....\n");
                return;
            default:
                printf("Invalid input. Please choose either 1 or 2.\n");
        }
    }while(switchOption != 2);
}


void remove_stopwords(){
    
    int removeOption;
    char confirmRemove;
    int settingsChanged = 0; //this is a flag used to determine whether the filter settings have been changed or not.
    do{
        if(settingsChanged == 1){
            printf("Stopword filtering has been changed - Please rebuild the Index Memory.\n");
        }
        if(use_stopwords == 1){
            printf("Filter stopwords: Enabled\n");
            printf("1. Disable stopword filtering\n");
        }
        else{
            printf("Filter stopwords: Disabled\n");
            printf("1. Enable stopword filtering\n");
        }
        printf("2. Return back to settings\n");
        printf("Please enter an option (1 or 2):");
        scanf("%d", &removeOption);
        switch(removeOption){
            case 2:
                printf("Returning back to settings...\n");
                return;
            case 1:
                if(use_stopwords == 1){
                    printf("After disabling stopword filtering, filler words found in your search query will not be skipped.\n");
                }
                else{
                    printf("After enabling stopword filtering, filler words found in your search query will be skipped.\n");
                }
                do{
                    printf("Do you confirm? (Y/N):");
                    scanf(" %c", &confirmRemove);
                    switch(confirmRemove){
                        case 'Y':
                            switch(use_stopwords){
                                case 1:
                                    use_stopwords = 0;
                                    settingsChanged = 1;
                                    printf("Stopword filtering is now disabled!\n");
                                    break;
                                case 0:
                                    use_stopwords = 1;
                                    settingsChanged = 1;
                                    printf("Stopword filtering is now enabled!\n");
                                    break;
                                }
                                break;
                        case 'N':
                            printf("No changes applied. Returning to previous screen...\n");
                            break;
                        default:
                            printf("Invalid input. Please enter \'Y\' to proceed or \'N\' to decline.\n");
                    }
                }while(confirmRemove != 'N' && confirmRemove != 'Y');
                break;
        default:
            printf("Invalid input. Please choose either 1 or 2.\n");
        }
    }while(removeOption != 2);
}
