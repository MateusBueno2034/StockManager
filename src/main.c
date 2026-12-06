#include "stock.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static const char *directory_argument(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--dados") == 0) return argv[2];
    return NULL;
}

static int launch(int argc, char **argv)
{
    terminal_setup();
    if (argc == 2 && strcmp(argv[1], "--versao") == 0) {
        puts("StockManager 0.1.0");
        return EXIT_SUCCESS;
    }
    char directory[PATH_SIZE];
    const char *path = directory_argument(argc, argv);
    if (argc != 1 && !path) {
        fputs("Uso: StockManager [--dados DIRETÓRIO | --versao]\n", stderr);
        return EXIT_FAILURE;
    }
    if (!path) {
        if (!default_directory(directory)) {
            fputs("Não foi possível localizar o diretório de dados do usuário.\n", stderr);
            return EXIT_FAILURE;
        }
        path = directory;
    }
    Storage storage;
    Stock stock = {0};
    if (!storage_open(&storage, path)) {
        fprintf(stderr, "Não foi possível acessar os dados em %s. Verifique as permissões e se o programa já está aberto.\n", path);
        return EXIT_FAILURE;
    }
    int status = storage_read(&storage, "stock.bin", &stock);
    if (status == 0) {
        stock.next_product = stock.next_movement = 1;
        status = storage_write(&storage, "stock.bin", &stock) ? 1 : -1;
    }
    int result = EXIT_FAILURE;
    if (status == 1) result = run_interface(&storage, &stock);
    else {
        fprintf(stderr, "Falha ao abrir ou inicializar stock.bin em %s.\n"
                        "Verifique as permissões e consulte a recuperação no README.\n", path);
        if (argc == 1) {
            char line[8];
            fputs("Pressione Enter para fechar.", stderr);
            (void)read_line(stdin, line, sizeof line);
        }
    }
    stock_free(&stock);
    platform_unlock(&storage);
    return result;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **arguments)
{
    char path[PATH_SIZE], option[32];
    char *argv[] = {"StockManager", option, path};
    if (argc > 3 || (argc >= 2 &&
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, arguments[1], -1,
                             option, (int)sizeof option, NULL, NULL)) ||
        (argc == 3 &&
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, arguments[2], -1,
                             path, (int)sizeof path, NULL, NULL))) {
        fputs("Argumentos inválidos.\n", stderr);
        return EXIT_FAILURE;
    }
    return launch(argc, argv);
}
#else
int main(int argc, char **argv)
{
    return launch(argc, argv);
}
#endif
