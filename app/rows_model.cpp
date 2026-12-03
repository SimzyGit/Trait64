// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rows_model.h"
#include <algorithm>

QVariant RowsModel::data(const QModelIndex &index, int role) const {
    if (role != Qt::UserRole || !index.isValid() || index.row() >= rows_.size())
        return {};
    return rows_[index.row()];
}

void RowsModel::setRows(const QVariantList &rows) {
    const int before = int(rows_.size()), after = int(rows.size());
    int head = 0;
    while (head < before && head < after && rows_[head] == rows[head])
        ++head;
    int tail = 0;
    while (tail < before - head && tail < after - head && rows_[before - 1 - tail] == rows[after - 1 - tail])
        ++tail;
    // Le milieu : ce qui est commun en taille est modifié sur place, le reste inséré ou ôté.
    const int oldMiddle = before - head - tail, newMiddle = after - head - tail;
    const int shared = std::min(oldMiddle, newMiddle);
    for (int i = 0; i < shared; ++i)
        rows_[head + i] = rows[head + i];
    if (shared > 0)
        emit dataChanged(index(head), index(head + shared - 1), {Qt::UserRole});
    if (newMiddle > oldMiddle) {
        beginInsertRows({}, head + shared, head + newMiddle - 1);
        for (int i = shared; i < newMiddle; ++i)
            rows_.insert(head + i, rows[head + i]);
        endInsertRows();
    } else if (oldMiddle > newMiddle) {
        beginRemoveRows({}, head + shared, head + oldMiddle - 1);
        rows_.remove(head + shared, oldMiddle - newMiddle);
        endRemoveRows();
    }
}
