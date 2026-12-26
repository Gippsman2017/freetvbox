#ifndef FREETVBOX_TITLE_SEARCH_H
#define FREETVBOX_TITLE_SEARCH_H

#define TITLE_SEARCH_STARTS 100
#define TITLE_SEARCH_PHRASE 90
#define TITLE_SEARCH_WORDS 80

int title_search_score(const char *query, const char *title);

#endif
