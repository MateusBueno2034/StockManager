#include "stock.h"
#include <string.h>

bool movement_valid(const Movement *movement)
{
    if (!movement->id || !movement->product_id || movement->before > MAX_QUANTITY
        || movement->after > MAX_QUANTITY || movement->quantity > MAX_QUANTITY
        || !valid_stamp(movement->timestamp)
        || !valid_text(movement->note, NOTE_SIZE, false)) return false;
    switch (movement->type) {
    case ENTRY:
        return movement->quantity && movement->before + movement->quantity == movement->after;
    case EXIT:
        return movement->quantity && movement->after + movement->quantity == movement->before;
    case ADJUSTMENT:
        return movement->after != movement->before && movement->quantity ==
            (movement->after > movement->before ? movement->after - movement->before
                                                : movement->before - movement->after);
    default: return false;
    }
}

bool move_stock(Stock *stock, const Storage *storage, uint32_t id,
                MovementType type, uint32_t quantity, const char *note)
{
    Product *product = find_product(stock, id);
    if (!product || !product->active || quantity > MAX_QUANTITY
        || !valid_text(note, NOTE_SIZE, false) || stock->next_movement == UINT32_MAX) return false;
    Movement movement = {0};
    movement.id = stock->next_movement;
    movement.product_id = id;
    movement.type = (uint32_t)type;
    movement.before = product->quantity;
    movement.quantity = quantity;
    switch (type) {
    case ENTRY: movement.after = movement.before + quantity; break;
    case EXIT:
        if (quantity > movement.before) return false;
        movement.after = movement.before - quantity;
        break;
    case ADJUSTMENT:
        movement.after = quantity;
        movement.quantity = quantity > movement.before ? quantity - movement.before
                                                       : movement.before - quantity;
        break;
    default: return false;
    }
    strcpy(movement.note, note);
    if (!timestamp_now(movement.timestamp) || !movement_valid(&movement)
        || !reserve_movements(stock, stock->movement_count + 1)) return false;
    Product original = *product;
    product->quantity = movement.after;
    memcpy(product->updated, movement.timestamp, STAMP_SIZE);
    stock->movements[stock->movement_count++] = movement;
    ++stock->next_movement;
    if (storage_write(storage, "stock.bin", stock)) return true;
    *product = original;
    --stock->movement_count;
    --stock->next_movement;
    return false;
}

bool movement_matches(const Movement *movement, const MovementFilter *filter)
{
    return !filter || ((!filter->product_id || movement->product_id == filter->product_id)
        && (!filter->type || movement->type == filter->type)
        && (!filter->from[0] || strncmp(movement->timestamp, filter->from, 10) >= 0)
        && (!filter->until[0] || strncmp(movement->timestamp, filter->until, 10) <= 0));
}

const char *movement_label(uint32_t type)
{
    switch (type) {
    case ENTRY: return "Entrada";
    case EXIT: return "Saída";
    case ADJUSTMENT: return "Ajuste";
    default: return "?";
    }
}
