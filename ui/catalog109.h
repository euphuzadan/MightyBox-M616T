/* See scripts/import-catalog.py. Public builds never embed local codes. */
#ifdef MIGHTYBOX_LOCAL_CATALOG
#include "catalog109.local.h"
#else
/* No lookup key can be empty. Keep the arrays valid in standard C. */
static const struct catalog_item {const char *code,*desc;} catalog_items[]={{"",""}};
static const struct catalog_game {const char *key;unsigned start,count;} catalog_games[]={{"",0,0}};
#endif
