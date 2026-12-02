/* Per compilare synctex_parser con MSVC: la libreria si aspetta questa macro dagli header di TeX Live (w2c), che qui non
   ci sono. Con MSVC non serve a niente: vuota. */
#ifndef ATTRIBUTE_FORMAT_PRINTF
#define ATTRIBUTE_FORMAT_PRINTF(STRING_INDEX, FIRST_TO_CHECK)
#endif
