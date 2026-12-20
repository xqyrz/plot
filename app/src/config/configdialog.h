// Copyright (C) 2023-2024 Stdware Collections (https://www.github.com/stdware)
// SPDX-License-Identifier: Apache-2.0

#ifndef CONFIGDIALOG_H
#define CONFIGDIALOG_H

#include <QDialog>

class QSettings;
class QStandardItem;
class QStandardItemModel;
class QTreeView;

// 以树形查看/修改 QSettings 的对话框。

class ConfigDialog : public QDialog {
    Q_OBJECT
public:
    // 使用默认 QSettings（基于 QCoreApplication 的 organization/application）
    explicit ConfigDialog(QWidget *parent = nullptr);
    // 使用指定的 organization/application 构造 QSettings
    ConfigDialog(const QString &organization, const QString &application = QString(), QWidget *parent = nullptr);
    ~ConfigDialog() override;

private Q_SLOTS:
    void reloadSettings();
    void addSetting();
    void removeSetting();
    void onItemChanged(QStandardItem *item);

private:
    void setupUi();
    void buildModel();
    QStandardItem *findGroup(QStandardItem *parent, const QString &name) const;

    enum ItemRole {
        FullKeyRole = Qt::UserRole + 1, // 叶子/分组的完整 key 路径
        OriginalValueRole,              // 叶子原始 QVariant，用于保留类型
        GroupRole,                      // 标记该项为分组
    };

    QSettings *m_settings = nullptr; // 由 this 托管内存
    QTreeView *m_tree = nullptr;
    QStandardItemModel *m_model = nullptr;
    bool m_loading = false; // 防止程序化 setData 触发 itemChanged 递归
};

#endif // CONFIGDIALOG_H
