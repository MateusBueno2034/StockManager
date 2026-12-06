#include "stock.h"

bool backup_create(const Storage *storage, const Stock *stock)
{
    return storage_write(storage, "backup.bin", stock);
}

bool backup_restore(const Storage *storage, Stock *stock)
{
    Stock backup = {0};
    if (storage_read(storage, "backup.bin", &backup) != 1) return false;
    if (backup.next_product < stock->next_product) backup.next_product = stock->next_product;
    if (backup.next_movement < stock->next_movement) backup.next_movement = stock->next_movement;
    if (!storage_write(storage, "stock.bin", &backup)) {
        stock_free(&backup);
        return false;
    }
    stock_free(stock);
    *stock = backup;
    return true;
}
