Observaciones:
El index_plugins.hpp no fue modificado en relación a su versión original.
La estructura esta implementada en index.hpp
El archivo index_dense fue modificado en ciertas cosas, pero no completo.

Es recomendable compilarlo de esta manera:
g++ -O3 -march=native -ffast-math -std=c++17 -I . acng_usearch_main.cpp -o acng_usearch.exe -pthread
