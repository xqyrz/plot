// Copyright (C) 2023-2024 Stdware Collections (https://www.github.com/stdware)
// SPDX-License-Identifier: Apache-2.0

#include "configdialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMetaType>
#include <QPushButton>
#include <QSettings>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>

namespace {

QString variantTypeName(const QVariant &value) {
    return QString::fromLatin1(value.typeName());
}

// 按原始类型把文本框内容转换回 QVariant，避免把 int/bool 等写成字符串。
QVariant valueFromText(const QString &text, const QVariant &original) {
    switch (original.userType()) {
        case QMetaType::Bool:
            return QVariant(text.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0 ||
                            text == QLatin1String("1"));
        case QMetaType::Int:
            return QVariant(text.toInt());
        case QMetaType::UInt:
            return QVariant(text.toUInt());
        case QMetaType::LongLong:
            return QVariant(text.toLongLong());
        case QMetaType::ULongLong:
            return QVariant(text.toULongLong());
        case QMetaType::Double:
            return QVariant(text.toDouble());
        case QMetaType::QByteArray:
            return QVariant(text.toUtf8());
        case QMetaType::QChar:
            return QVariant(text.isEmpty() ? QChar() : text.at(0));
        case QMetaType::QStringList:
            return QVariant(text.split(QLatin1Char(','), Qt::SkipEmptyParts));
        default:
            return QVariant(text);
    }
}

} // namespace

ConfigDialog::ConfigDialog(QWidget *parent)
    : QDialog(parent), m_settings(new QSettings(this)) {
    setupUi();
}

ConfigDialog::ConfigDialog(const QString &organization, const QString &application, QWidget *parent)
    : QDialog(parent),
      m_settings(new QSettings(QSettings::UserScope, organization, application, this)) {
    setupUi();
}

ConfigDialog::~ConfigDialog() = default;

void ConfigDialog::setupUi() {
    setWindowTitle(tr("Settings"));
    resize(720, 480);

    auto *pathLabel = new QLabel(tr("File: %1").arg(m_settings->fileName()), this);
    pathLabel->setWordWrap(true);

    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({tr("Key"), tr("Value"), tr("Type")});

    m_tree = new QTreeView(this);
    m_tree->setModel(m_model);
    m_tree->setAlternatingRowColors(true);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->setColumnWidth(0, 260);

    connect(m_model, &QStandardItemModel::itemChanged, this, &ConfigDialog::onItemChanged);

    auto *reloadButton = new QPushButton(tr("Reload"), this);
    auto *addButton = new QPushButton(tr("Add..."), this);
    auto *removeButton = new QPushButton(tr("Remove"), this);
    connect(reloadButton, &QPushButton::clicked, this, &ConfigDialog::reloadSettings);
    connect(addButton, &QPushButton::clicked, this, &ConfigDialog::addSetting);
    connect(removeButton, &QPushButton::clicked, this, &ConfigDialog::removeSetting);

    auto *toolLayout = new QHBoxLayout;
    toolLayout->addWidget(reloadButton);
    toolLayout->addWidget(addButton);
    toolLayout->addWidget(removeButton);
    toolLayout->addStretch();

    // 修改即时生效（setValue + sync），因此只提供 Close，避免 Cancel 的语义误导
    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttonBox->button(QDialogButtonBox::Close), &QPushButton::clicked, this, [this]() {
        m_settings->sync();
        accept();
    });

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addWidget(pathLabel);
    mainLayout->addLayout(toolLayout);
    mainLayout->addWidget(m_tree);
    mainLayout->addWidget(buttonBox);

    buildModel();
}

void ConfigDialog::buildModel() {
    m_loading = true;
    m_model->clear();
    m_model->setHorizontalHeaderLabels({tr("Key"), tr("Value"), tr("Type")});

    const QStringList keys = m_settings->allKeys();
    for (const QString &key : keys) {
        const QVariant value = m_settings->value(key);
        const QStringList parts = key.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.isEmpty()) {
            continue;
        }

        QStandardItem *parent = m_model->invisibleRootItem();
        QString path;
        // 中间的 parts 作为分组节点
        for (int i = 0; i < parts.size() - 1; ++i) {
            const QString &name = parts.at(i);
            path += path.isEmpty() ? name : path + QLatin1Char('/') + name;
            QStandardItem *group = findGroup(parent, name);
            if (!group) {
                auto *groupItem = new QStandardItem(name);
                groupItem->setEditable(false);
                groupItem->setData(path, FullKeyRole);
                groupItem->setData(true, GroupRole);

                auto *emptyValue = new QStandardItem;
                emptyValue->setEditable(false);
                emptyValue->setData(path, FullKeyRole);
                emptyValue->setData(true, GroupRole);

                auto *emptyType = new QStandardItem;
                emptyType->setEditable(false);
                emptyType->setData(path, FullKeyRole);
                emptyType->setData(true, GroupRole);

                parent->appendRow({groupItem, emptyValue, emptyType});
                group = groupItem;
            }
            parent = group;
        }

        const QString leafName = parts.last();
        const QString fullKey = path.isEmpty() ? leafName : path + QLatin1Char('/') + leafName;

        auto *keyItem = new QStandardItem(leafName);
        keyItem->setEditable(false);
        keyItem->setData(fullKey, FullKeyRole);

        auto *valueItem = new QStandardItem(value.toString());
        valueItem->setData(value, OriginalValueRole);
        valueItem->setData(fullKey, FullKeyRole);
        valueItem->setToolTip(value.toString());

        auto *typeItem = new QStandardItem(variantTypeName(value));
        typeItem->setEditable(false);
        typeItem->setData(fullKey, FullKeyRole);

        parent->appendRow({keyItem, valueItem, typeItem});
    }

    m_tree->expandAll();
    m_loading = false;
}

QStandardItem *ConfigDialog::findGroup(QStandardItem *parent, const QString &name) const {
    if (!parent) {
        return nullptr;
    }
    for (int row = 0; row < parent->rowCount(); ++row) {
        QStandardItem *child = parent->child(row, 0);
        if (child && child->data(GroupRole).toBool() && child->text() == name) {
            return child;
        }
    }
    return nullptr;
}

void ConfigDialog::onItemChanged(QStandardItem *item) {
    if (m_loading || !item || item->column() != 1) {
        return;
    }
    const QString fullKey = item->data(FullKeyRole).toString();
    if (fullKey.isEmpty()) {
        return;
    }
    const QVariant original = item->data(OriginalValueRole);
    const QVariant newValue = valueFromText(item->text(), original);
    m_settings->setValue(fullKey, newValue);
    m_settings->sync();

    m_loading = true;
    item->setData(newValue, OriginalValueRole);
    item->setToolTip(newValue.toString());
    m_loading = false;
}

void ConfigDialog::reloadSettings() {
    m_settings->sync(); // 写回本地改动并重新读取其他进程的修改
    buildModel();
}

void ConfigDialog::addSetting() {
    bool ok = false;
    const QString key = QInputDialog::getText(this, tr("Add setting"),
                                              tr("Key ('/' for groups):"), QLineEdit::Normal,
                                              QString(), &ok)
                            .trimmed();
    if (!ok || key.isEmpty()) {
        return;
    }
    bool valueOk = false;
    const QString value = QInputDialog::getText(this, tr("Add setting"),
                                                tr("Value for '%1':").arg(key), QLineEdit::Normal,
                                                QString(), &valueOk);
    if (!valueOk) {
        return;
    }
    m_settings->setValue(key, value);
    m_settings->sync();
    buildModel();
}

void ConfigDialog::removeSetting() {
    const QModelIndex index = m_tree->currentIndex();
    if (!index.isValid()) {
        return;
    }
    QStandardItem *item = m_model->itemFromIndex(index);
    if (!item) {
        return;
    }
    const QString fullKey = item->data(FullKeyRole).toString();
    if (fullKey.isEmpty()) {
        return;
    }
    if (item->data(GroupRole).toBool()) {
        // 删除整个分组：移除该前缀下的所有 key
        const QString prefix = fullKey + QLatin1Char('/');
        const QStringList allKeys = m_settings->allKeys();
        for (const QString &key : allKeys) {
            if (key.startsWith(prefix)) {
                m_settings->remove(key);
            }
        }
    } else {
        m_settings->remove(fullKey);
    }
    m_settings->sync();
    buildModel();
}
