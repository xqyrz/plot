//
// Created by x on 2025/9/24.
//

#include "plottree.h"

PlotTree::PlotTree(QWidget *parent):
QTreeView(parent){
    setMinimumWidth(200);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
}
