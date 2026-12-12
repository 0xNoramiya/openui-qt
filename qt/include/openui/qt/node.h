// SPDX-License-Identifier: MIT
// The keyed element model QML renders: one OpenUINode per element position, kept across
// re-evaluations so delegates are updated in place and never recreated.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QAbstractListModel>
#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QString>
#include <QVariant>
#include <vector>

#include "openui/value.hpp"

class OpenUIRenderer;

/// An action plan or `$binding` from a prop, passed back to `ui.triggerAction` / `ui.stateField`.
/// Stable for its prop position; `revision` changes when the value does.
class OpenUIValueHandle : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ValueHandle)
    QML_UNCREATABLE("Created by the renderer")
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    /// A plan's step types: run_query, run_mutation, continue_conversation, open_url, set, reset,
    /// custom_action.
    Q_PROPERTY(QStringList stepTypes READ stepTypes NOTIFY changed)

public:
    explicit OpenUIValueHandle(QObject* parent = nullptr) : QObject(parent) {}
    [[nodiscard]] QString kind() const;
    /// A binding's `$variable`.
    [[nodiscard]] QString target() const;
    [[nodiscard]] QStringList stepTypes() const;
    [[nodiscard]] int revision() const { return revision_; }
    [[nodiscard]] const openui::Value& value() const { return value_; }
    void setValue(const openui::Value& v);

signals:
    void changed();

private:
    openui::Value value_;
    int revision_ = 0;
};

/// One element at one position of the tree.
class OpenUINode : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Node)
    QML_UNCREATABLE("Created by the renderer")
    Q_PROPERTY(QString typeName READ typeName CONSTANT)
    Q_PROPERTY(QString key READ key CONSTANT)
    Q_PROPERTY(QString statementId READ statementId NOTIFY statementIdChanged)
    Q_PROPERTY(bool partial READ partial NOTIFY partialChanged)
    /// The evaluated props. Child elements are Nodes, element arrays NodeLists, action plans and
    /// bindings ValueHandles, other values plain QML values.
    Q_PROPERTY(QQmlPropertyMap* props READ props CONSTANT)
    /// Increments whenever any prop changes.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    /// Increments whenever this node or any node below it changes (e.g. a tab's content streams).
    Q_PROPERTY(int deepRevision READ deepRevision NOTIFY deepRevisionChanged)

public:
    OpenUINode(QString key, QString typeName, OpenUIRenderer* renderer, QObject* parent = nullptr);
    [[nodiscard]] QString typeName() const { return typeName_; }
    [[nodiscard]] QString key() const { return key_; }
    [[nodiscard]] QString statementId() const { return statementId_; }
    [[nodiscard]] bool partial() const { return partial_; }
    [[nodiscard]] QQmlPropertyMap* props() const { return props_; }
    [[nodiscard]] int revision() const { return revision_; }
    [[nodiscard]] int deepRevision() const { return deepRevision_; }
    void bumpDeepRevision() {
        ++deepRevision_;
        emit deepRevisionChanged();
    }
    [[nodiscard]] OpenUIRenderer* renderer() const { return renderer_; }
    /// The element this node rendered last (raw props, for bindings and actions).
    [[nodiscard]] const openui::ElementPtr& element() const { return element_; }
    [[nodiscard]] OpenUINode* parentNode() const { return parentNode_; }

    // Reconciler API
    void setElement(const openui::ElementPtr& el) { element_ = el; }
    void setParentNode(OpenUINode* p) { parentNode_ = p; }
    void setStatementId(const QString& id);
    void setPartial(bool p);
    /// Sets the prop when it differs; returns true if it changed.
    bool setProp(const QString& name, const QVariant& value, const openui::Value& raw);
    /// Removes props not in `keep`.
    void retainProps(const QSet<QString>& keep);
    void bumpRevision();

signals:
    void statementIdChanged();
    void partialChanged();
    void revisionChanged();
    void deepRevisionChanged();

private:
    QString key_;
    QString typeName_;
    QString statementId_;
    bool partial_ = false;
    QQmlPropertyMap* props_;
    QHash<QString, openui::Value> raw_;
    int revision_ = 0;
    int deepRevision_ = 0;
    QPointer<OpenUIRenderer> renderer_;
    openui::ElementPtr element_;
    QPointer<OpenUINode> parentNode_;
};

/// An array prop holding elements, as a list model: rows are inserted, removed and moved by key,
/// so a Repeater keeps its existing delegates. Roles: `node` (Node or null), `value` (a non-element
/// item), `key`.
class OpenUINodeList : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(NodeList)
    QML_UNCREATABLE("Created by the renderer")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// The items as an array (Nodes, or plain values for non-element items); notifies on any change.
    Q_PROPERTY(QVariantList nodes READ toArray NOTIFY itemsChanged)

public:
    struct Item {
        QString key;
        QPointer<OpenUINode> node;
        QVariant value;
    };
    enum Roles { NodeRole = Qt::UserRole + 1, ValueRole, KeyRole };

    explicit OpenUINodeList(QObject* parent = nullptr) : QAbstractListModel(parent) {}
    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return static_cast<int>(items_.size()); }
    /// The node (or plain value) at `index`.
    Q_INVOKABLE QVariant get(int index) const;
    /// All items as a JS array of nodes/values.
    Q_INVOKABLE QVariantList toArray() const;

    /// Keyed diff: rows whose key survives keep their identity.
    void setItems(std::vector<Item> next);

signals:
    void countChanged();
    void itemsChanged();

private:
    std::vector<Item> items_;
};

/// `NodeModel.of(x)`: a Repeater model for a Node, a NodeList or an array of Nodes (empty otherwise);
/// `NodeModel.nodes(x)`: the same as a plain array.
class OpenUINodeModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(NodeModel)
    QML_SINGLETON

public:
    using QObject::QObject;
    Q_INVOKABLE QVariant of(const QVariant& value) const;
    Q_INVOKABLE QVariantList nodes(const QVariant& value) const;
    Q_INVOKABLE bool isNode(const QVariant& value) const;
};
