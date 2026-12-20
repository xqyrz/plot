// Copyright (C) 2023-2024 Stdware Collections (https://www.github.com/stdware)
// SPDX-License-Identifier: Apache-2.0

#ifndef CONFIGBROWSERDIALOG_H
#define CONFIGBROWSERDIALOG_H

#include <QDialog>

#include <QHash>
#include <QVariant>

class QSettings;
class QtProperty;
class QtVariantProperty;
class QtVariantPropertyManager;
class QtVariantEditorFactory;
class QtTreePropertyBrowser;

// 基于 QtPropertyBrowser 的 QSettings 查看/编辑器。
// 与 ConfigDialog 功能对标，但用 QtTreePropertyBrowser 展示：
//   - key 中的 '/' 作为分组层级（QtVariantPropertyManager::groupTypeId）
//   - 叶子节点按 QVariant 类型使用对应的属性编辑器，直接可视化编辑
//   - 编辑结果实时写回 QSettings
class ConfigBrowserDialog : public QDialog {
    Q_OBJECT
public:
    // 使用默认 QSettings（基于 QCoreApplication 的 organization/application）
    explicit ConfigBrowserDialog(QWidget *parent = nullptr);
    // 使用指定的 organization/application 构造 QSettings
    ConfigBrowserDialog(const QString &organization, const QString &application = QString(),
                        QWidget *parent = nullptr);
    ~ConfigBrowserDialog() override;

private Q_SLOTS:
    void onValueChanged(QtProperty *property, const QVariant &value);
    void reloadSettings();
    void addSetting();
    void removeSetting();

private:
    void setupUi();
    void buildProperties();
    static QVariant convertToOriginalType(const QVariant &edited, int originalType);

    QSettings *m_settings = nullptr; // 由 this 托管内存
    QtTreePropertyBrowser *m_browser = nullptr;
    QtVariantPropertyManager *m_manager = nullptr;
    QtVariantEditorFactory *m_factory = nullptr;

    QHash<QtProperty *, QString> m_propertyKeys;   // 叶子属性 -> 完整 key
    QHash<QtProperty *, int> m_propertyTypes;      // 叶子属性 -> 原始 QVariant 类型
    QHash<QString, QtProperty *> m_groupByPath;    // 分组路径 -> 分组属性
    bool m_loading = false;                        // 防止程序化 setValue 触发回写
};

#endif // CONFIGBROWSERDIALOG_H
