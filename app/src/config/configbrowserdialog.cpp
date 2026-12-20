// Copyright (C) 2023-2024 Stdware Collections (https://www.github.com/stdware)
// SPDX-License-Identifier: Apache-2.0

#include "configbrowserdialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMetaType>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include "qtpropertymanager.h"
#include "qtvariantproperty.h"
#include "qttreepropertybrowser.h"

// QtVariantPropertyManager 不直接支持的类型（如 UInt / LongLong / ByteArray / StringList 等）
// 统一以字符串展示，编辑后再按原始类型转换回去，尽量保住 QSettings 里的类型。
namespace {

bool isSupportedValueType(const QtVariantPropertyManager *manager, int type) {
    return manager->isPropertyTypeSupported(type);
}

QString displayString(const QVariant &value) {
    if (value.userType() == QVariant::StringList) {
        return value.toStringList().join(QLatin1Char(','));
    }
    if (value.userType() == QVariant::ByteArray) {
        return QString::fromUtf8(value.toByteArray());
    }
    return value.toString();
}

// 鼠标悬停在属性上时显示的数据类型文字（tooltip）
QString typeNameOf(int valueType, bool supported) {
    const char *name = QMetaType::typeName(valueType);
    QString typeName = name ? QString::fromLatin1(name)
                            : QStringLiteral("Unknown(%1)").arg(valueType);
    // 不支持的类型被降级为字符串展示，标注出来以免误解
    return supported ? typeName : typeName + QStringLiteral(" (shown as String)");
}

} // namespace

ConfigBrowserDialog::ConfigBrowserDialog(QWidget *parent)
    : QDialog(parent), m_settings(new QSettings(this)) {
    setupUi();
}

ConfigBrowserDialog::ConfigBrowserDialog(const QString &organization, const QString &application,
                                         QWidget *parent)
    : QDialog(parent),
      m_settings(new QSettings(QSettings::UserScope, organization, application, this)) {
    setupUi();
}

ConfigBrowserDialog::~ConfigBrowserDialog() = default;

void ConfigBrowserDialog::setupUi() {
    setWindowTitle(tr("Settings Browser"));
    resize(640, 480);

    auto *pathLabel = new QLabel(tr("File: %1").arg(m_settings->fileName()), this);
    pathLabel->setWordWrap(true);

    m_manager = new QtVariantPropertyManager(this);
    m_factory = new QtVariantEditorFactory(this);
    m_browser = new QtTreePropertyBrowser(this);
    m_browser->setFactoryForManager(m_manager, m_factory);
    m_browser->setPropertiesWithoutValueMarked(true);
    m_browser->setRootIsDecorated(true);
    m_browser->setAlternatingRowColors(true);
    m_browser->setResizeMode(QtTreePropertyBrowser::Interactive);
    m_browser->setSplitterPosition(260);

    connect(m_manager, &QtVariantPropertyManager::valueChanged, this,
            &ConfigBrowserDialog::onValueChanged);

    auto *reloadButton = new QPushButton(tr("Reload"), this);
    auto *addButton = new QPushButton(tr("Add..."), this);
    auto *removeButton = new QPushButton(tr("Remove"), this);
    connect(reloadButton, &QPushButton::clicked, this, &ConfigBrowserDialog::reloadSettings);
    connect(addButton, &QPushButton::clicked, this, &ConfigBrowserDialog::addSetting);
    connect(removeButton, &QPushButton::clicked, this, &ConfigBrowserDialog::removeSetting);

    auto *toolLayout = new QHBoxLayout;
    toolLayout->addWidget(reloadButton);
    toolLayout->addWidget(addButton);
    toolLayout->addWidget(removeButton);
    toolLayout->addStretch();

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttonBox->button(QDialogButtonBox::Close), &QPushButton::clicked, this, [this]() {
        m_settings->sync();
        accept();
    });

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->addWidget(pathLabel);
    mainLayout->addLayout(toolLayout);
    mainLayout->addWidget(m_browser);
    mainLayout->addWidget(buttonBox);

    buildProperties();
}

void ConfigBrowserDialog::buildProperties() {
    m_loading = true;
    m_browser->clear();
    m_manager->clear();
    m_propertyKeys.clear();
    m_propertyTypes.clear();
    m_groupByPath.clear();

    const QStringList keys = m_settings->allKeys();
    for (const QString &key : keys) {
        const QStringList parts = key.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        if (parts.isEmpty()) {
            continue;
        }

        QtVariantProperty *parent = nullptr;
        QString path;
        // 中间的 parts 作为分组（使用 groupTypeId，组内无值，仅用于层级展示）
        for (int i = 0; i < parts.size() - 1; ++i) {
            const QString &name = parts.at(i);
            path += path.isEmpty() ? name : path + QLatin1Char('/') + name;
            QtVariantProperty *group =
                m_manager->variantProperty(m_groupByPath.value(path, nullptr));
            if (!group) {
                group = m_manager->addProperty(QtVariantPropertyManager::groupTypeId(), name);
                m_groupByPath.insert(path, group);
                if (parent) {
                    parent->addSubProperty(group);
                } else {
                    m_browser->addProperty(group);
                }
            }
            parent = group;
        }

        const QString leafName = parts.last();
        const QVariant value = m_settings->value(key);
        const int originalType = value.userType();
        const bool supported = isSupportedValueType(m_manager, originalType);
        const int displayType = supported ? originalType : QVariant::String;

        QtVariantProperty *property = m_manager->addProperty(displayType, leafName);
        if (!property) {
            continue;
        }
        property->setValue(supported ? value : QVariant(displayString(value)));
        // 鼠标悬停在该属性（值列）上时显示其数据类型
        property->setToolTip(typeNameOf(originalType, supported));
        m_propertyKeys.insert(property, key);
        m_propertyTypes.insert(property, originalType);

        if (parent) {
            parent->addSubProperty(property);
        } else {
            m_browser->addProperty(property);
        }
    }

    m_loading = false;
}

QVariant ConfigBrowserDialog::convertToOriginalType(const QVariant &edited, int originalType) {
    if (edited.userType() == originalType) {
        return edited;
    }
    const QString text = edited.toString();
    switch (originalType) {
        case QVariant::Bool:
            return QVariant(text.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0 ||
                            text == QLatin1String("1"));
        case QVariant::Int:
            return QVariant(text.toInt());
        case QVariant::UInt:
            return QVariant(text.toUInt());
        case QVariant::LongLong:
            return QVariant(text.toLongLong());
        case QVariant::ULongLong:
            return QVariant(text.toULongLong());
        case QVariant::Double:
            return QVariant(text.toDouble());
        case QVariant::Char:
            return QVariant(text.isEmpty() ? QChar() : text.at(0));
        case QVariant::ByteArray:
            return QVariant(text.toUtf8());
        case QVariant::StringList:
            return QVariant(text.split(QLatin1Char(','), Qt::SkipEmptyParts));
        default:
            return edited;
    }
}

void ConfigBrowserDialog::onValueChanged(QtProperty *property, const QVariant &value) {
    if (m_loading || !property) {
        return;
    }
    const QString key = m_propertyKeys.value(property);
    if (key.isEmpty()) {
        return; // 分组节点，不写回
    }
    const int originalType = m_propertyTypes.value(property, QVariant::Invalid);
    m_settings->setValue(key, convertToOriginalType(value, originalType));
    m_settings->sync();
}

void ConfigBrowserDialog::reloadSettings() {
    m_settings->sync(); // 写回本地改动并重新读取其他进程的修改
    buildProperties();
}

void ConfigBrowserDialog::addSetting() {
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
    buildProperties();
}

void ConfigBrowserDialog::removeSetting() {
    QtBrowserItem *item = m_browser->currentItem();
    if (!item) {
        return;
    }
    QtProperty *property = item->property();

    const QString key = m_propertyKeys.value(property);
    if (!key.isEmpty()) {
        m_settings->remove(key); // 叶子节点：删除单个 key
    } else {
        // 分组节点：删除该前缀下的所有 key
        const QString prefix = m_groupByPath.key(property);
        if (prefix.isEmpty()) {
            return;
        }
        const QString keyPrefix = prefix + QLatin1Char('/');
        const QStringList allKeys = m_settings->allKeys();
        for (const QString &k : allKeys) {
            if (k.startsWith(keyPrefix)) {
                m_settings->remove(k);
            }
        }
    }
    m_settings->sync();
    buildProperties();
}
