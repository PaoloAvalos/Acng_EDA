#define USEARCH_USE_FP16LIB 0
#include "usearch/index_dense.hpp"

#include <vector>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <thread>
#include <atomic>
#include <string>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <random>
#include <algorithm>

using namespace std;
using namespace unum::usearch;

vector<float> cargar(const string &ruta, int &tamano, int &dimensiones)
{
    vector<float> datos;
    ifstream archivo(ruta, ios::binary);
    if (!archivo)
    {
        cout << "nao se posso abrir" << endl;
        exit(1);
    }
    tamano = 0;
    dimensiones = 0;
    int temp = 0;
    while (archivo.read((char *)&temp, sizeof(int)))
    {
        dimensiones = temp;
        int inicio = datos.size();
        datos.resize(inicio + temp);
        archivo.read((char *)(datos.data() + inicio), sizeof(float) * temp);
        if (!archivo)
        {
            datos.resize(inicio);
            break;
        }
        tamano++;
    }
    return datos;
}

float distancia_l2sq(float *a, float *b, int dim)
{
    float suma = 0;
    for (int d = 0; d < dim; d++)
    {
        float dif = *(a + d) - *(b + d);
        suma = suma + dif * dif;
    }
    return suma;
}

struct Vecino_pal_fuerza
{
    float dist;
    int id;
    bool operator<(const Vecino_pal_fuerza &otro) const
    {
        return dist < otro.dist;
    }
};

vector<Vecino_pal_fuerza> vecinos_reales(vector<float> &datinhos, int n, int dim, float *q, int id, int k)
{
    vector<Vecino_pal_fuerza> todos;
    todos.reserve(n);
    for (int i = 0; i < n; i++)
    {
        if (i == id)
        {
            continue;
        }
        Vecino_pal_fuerza temp;
        temp.dist = distancia_l2sq(q, datinhos.data() + i * dim, dim);
        temp.id = i;
        todos.push_back(temp);
    }
    partial_sort(todos.begin(), todos.begin() + k, todos.end());
    todos.resize(k);
    return todos;
}

void agregar_todos(index_dense_t &indice, vector<float> &datinhos, int n, int dim, int hilos)
{
    atomic<int> siguiente(0);
    vector<thread> trabajadores;
    for (int h = 0; h < hilos; h++)
    {
        trabajadores.push_back(thread([&, h]()
                                      {
            while (true)
            {
                int i = siguiente.fetch_add(1);
                if (i >= n)
                {
                    break;
                }
                indice.add(i, datinhos.data() + i * dim, h);
            } }));
    }
    for (int h = 0; h < hilos; h++)
    {
        trabajadores[h].join();
    }
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        cout << "Uso: acng_usearch.exe base.fvecs" << endl;
        return 1;
    }
    string anterior = "acng_indice.usearch";
    int L_busqueda = 200;
    int chambeadores = thread::hardware_concurrency();
    if (chambeadores < 1)
    {
        chambeadores = 1;
    }

    int canti = 0;
    int dim = 0;
    vector<float> datinhos = cargar(argv[1], canti, dim);
    cout << "El archivo tiene: " << canti << " , sus dimensiones son:dimensiones " << dim << endl;

    metric_punned_t metrica(dim, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
    index_dense_config_t configu;
    configu.acng.K = 200;
    configu.acng.M = 50;
    configu.acng.L = 40;
    configu.acng.C = 500;
    configu.acng.alfa_0 = 0.9;
    configu.acng.alfa_max = 1.6;
    configu.acng.alfa_incremento = 0.05;
    configu.acng.rho = 0.1;

    ifstream existe(anterior, ios::binary);
    bool esvalid = (bool)existe;
    existe.close();
    if (esvalid == false)
    {
        mt19937 gen(42);
        uniform_int_distribution<int> randomazo(0, canti - 1);
        double dist_prom = 0;
        for (int j = 0; j < 100; j++)
        {
            int id = randomazo(gen);
            vector<Vecino_pal_fuerza> temp = vecinos_reales(datinhos, canti, dim, datinhos.data() + id * dim, id, 1);
            dist_prom = dist_prom + sqrt(temp[0].dist);
        }
        dist_prom = dist_prom / 100;
        configu.acng.torque = 0.1 * dist_prom;
    }
    auto creado = index_dense_t::make(metrica, configu);
    index_dense_t indice_grafito = std::move(creado.index);

    if (esvalid == true)
    {
        auto cargado = indice_grafito.load(anterior.c_str());
        if (!cargado)
        {
            cout << "No se pudo cargar " << anterior << ": " << cargado.error.what() << endl;
            return 1;
        }
        indice_grafito.reserve(index_limits_t(indice_grafito.size(), chambeadores));
    }
    else
    {
        cout << "No existe " << anterior << ": construyendo el alpha-CNG con tau = " << fixed << setprecision(2) << configu.acng.torque << endl;
        indice_grafito.reserve(index_limits_t(canti, chambeadores));
        agregar_todos(indice_grafito, datinhos, canti, dim, chambeadores);
        auto construido = indice_grafito.build(chambeadores);
        if (!construido)
        {
            cout << "Error al construir: " << construido.error.what() << endl;
            return 1;
        }
        indice_grafito.save(anterior.c_str());
        cout << "Listo. Guardado en " << anterior << " (la proxima vez solo se carga)." << endl;
    }
    cout << "Indice listo: " << indice_grafito.size() << " vectores" << endl;

    cout << fixed;
    while (true)
    {
        int opcion = 0;
        int idde_entrada = -1;
        int k = 0;
        vector<float> escrito(dim);
        float *consulta = nullptr;

        cout << endl << "1 = buscar por id, 2 = escribir un vector, -1 = salir: ";
        if (!(cin >> opcion) || opcion < 0)
        {
            break;
        }
        if (opcion == 1)
        {
            cout << " Ingresa un Id del vector (0 a " << canti - 1 << "): ";
            if (!(cin >> idde_entrada))
            {
                break;
            }
            if (idde_entrada < 0 || idde_entrada >= canti)
            {
                cout << "Ese id no existe." << endl;
                continue;
            }
            consulta = datinhos.data() + idde_entrada * dim;
        }
        else if (opcion == 2)
        {
            cout << "Escribe los " << dim << " numeros del vector separados por espacios: ";
            bool leyo = true;
            for (int d = 0; d < dim; d++)
            {
                if (!(cin >> escrito[d]))
                {
                    leyo = false;
                    break;
                }
            }
            if (leyo == false)
            {
                break;
            }
            consulta = escrito.data();
        }
        else
        {
            cout << "Opcion no valida." << endl;
            continue;
        }

        cout << "Cuantos vecinos (k): ";
        if (!(cin >> k))
        {
            break;
        }
        if (k < 1)
        {
            k = 1;
        }
        if (k > canti - 1)
        {
            k = canti - 1;
        }

        indice_grafito.change_expansion_search(max(L_busqueda, k + 1));
        auto resultado = indice_grafito.search(consulta, k + 1);
        vector<int> ids;
        vector<float> distancias;
        for (int x = 0; x < resultado.size() && ids.size() < k; x++)
        {
            int encontrado = resultado[x].member.key;
            if (encontrado == idde_entrada)
            {
                continue;
            }
            ids.push_back(encontrado);
            distancias.push_back(sqrt(resultado[x].distance));
        }

        if (opcion == 1)
        {
            cout << "Los " << k << " vecinos mas cercanos del vector " << idde_entrada << ":" << endl;
        }
        else
        {
            cout << "Los " << k << " vecinos mas cercanos del vector que escribiste:" << endl;
        }
        for (int j = 0; j < ids.size(); j++)
        {
            cout << setw(5) << j + 1 << ".  id " << setw(8) << ids[j] << "   distancia " << setprecision(3) << distancias[j] << endl;
        }

        vector<Vecino_pal_fuerza> reales = vecinos_reales(datinhos, canti, dim, consulta, idde_entrada, k);
        vector<bool> comprobacion(canti, false);
        for (int j = 0; j < k; j++)
        {
            comprobacion[reales[j].id] = true;
        }

        cout << "comparando contra los " << canti << " vectores:" << endl;
        cout << setw(5) << "numero" << setw(12) << "respuesta" << setw(8) << "bien?" << setw(16) << "vecino real" << setw(12) << "distancia" << endl;
        int bien = 0;
        for (int j = 0; j < k; j++)
        {
            cout << setw(5) << j + 1;
            if (j < ids.size())
            {
                bool ok = comprobacion[ids[j]];
                if (ok == true)
                {
                    bien++;
                }
                cout << setw(12) << ids[j];
                if (ok == true)
                {
                    cout << setw(8) << "BIEN";
                }
                else
                {
                    cout << setw(8) << "MAL";
                }
            }
            else
            {
                cout << setw(12) << "-" << setw(8) << "MAL";
            }
            cout << setw(16) << reales[j].id << setw(12) << setprecision(3) << sqrt(reales[j].dist) << endl;
        }
        cout << "Correctos: " << bien << " de " << k << endl;
    }
    cout << "Fin." << endl;
    return 0;
}