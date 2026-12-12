// SPDX-License-Identifier: MIT
#include "openui/qt/node.h"

#include <QJSValue>
#include <QSet>
#include <unordered_map>

#include "openui/qt/renderer.h"

// ─── ValueHandle ───

QString OpenUIValueHandle::kind() const {
    if (value_.isPlan()) return QStringLiteral("plan");
    if (value_.isBinding()) return QStringLiteral("binding");
    if (value_.isObject()) return QStringLiteral("config");
    return QStringLiteral("value");
}

QString OpenUIValueHandle::target() const {
    return value_.isBinding() ? QString::fromStdString(value_.asBinding().target) : QString();
}

QStringList OpenUIValueHandle::stepTypes() const {
    QStringList out;
    if (!value_.isPlan()) return out;
    using T = openui::ActionStep::Type;
    for (const auto& st : value_.asPlan().steps) {
        switch (st->type) {
            case T::Run:
                out << (st->refType == "mutation" ? QStringLiteral("run_mutation") : QStringLiteral("run_query"));
                break;
            case T::ContinueConversation:
                out << QStringLiteral("continue_conversation");
                break;
            case T::OpenUrl:
                out << QStringLiteral("open_url");
                break;
            case T::Set:
                out << QStringLiteral("set");
                break;
            case T::Reset:
                out << QStringLiteral("reset");
                break;
            case T::Custom:
                out << QStringLiteral("custom_action");
                break;
        }
    }
    return out;
}

void OpenUIValueHandle::setValue(const openui::Value& v) {
    // Plans and bindings are rebuilt on every evaluation; compare their JSON shape.
    if (v.deepEquals(value_) && v.index() == value_.index()) {
        value_ = v;  // keep the newest AST without a change signal
        return;
    }
    value_ = v;
    ++revision_;
    emit changed();
}

// ─── Node ───

OpenUINode::OpenUINode(QString key, QString typeName, OpenUIRenderer* renderer, QObject* parent)
    : QObject(parent),
      key_(std::move(key)),
      typeName_(std::move(typeName)),
      props_(new QQmlPropertyMap(this)),
      renderer_(renderer) {}

void OpenUINode::setStatementId(const QString& id) {
    if (id == statementId_) return;
    statementId_ = id;
    emit statementIdChanged();
}

void OpenUINode::setPartial(bool p) {
    if (p == partial_) return;
    partial_ = p;
    emit partialChanged();
}

bool OpenUINode::setProp(const QString& name, const QVariant& value, const openui::Value& raw) {
    raw_.insert(name, raw);
    if (props_->contains(name)) {
        const QVariant old = props_->value(name);
        // Same QObject (node, list, handle) or equal plain data: no change signal.
        if (old.metaType() == value.metaType() && old == value) return false;
    }
    props_->insert(name, value);
    return true;
}

void OpenUINode::retainProps(const QSet<QString>& keep) {
    for (const QString& k : props_->keys()) {
        if (keep.contains(k)) continue;
        // A dropped prop reads as undefined; QQmlPropertyMap cannot remove a key.
        if (props_->value(k).isValid()) props_->insert(k, QVariant());
        raw_.remove(k);
    }
}

void OpenUINode::bumpRevision() {
    ++revision_;
    emit revisionChanged();
}

// ─── NodeList ───

int OpenUINodeList::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(items_.size());
}

QVariant OpenUINodeList::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count()) return {};
    const Item& it = items_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case NodeRole:
            return it.node ? QVariant::fromValue<QObject*>(it.node.data()) : QVariant::fromValue(nullptr);
        case ValueRole:
            return it.node ? QVariant::fromValue<QObject*>(it.node.data()) : it.value;
        case KeyRole:
            return it.key;
        default:
            return {};
    }
}

QHash<int, QByteArray> OpenUINodeList::roleNames() const {
    return {{NodeRole, "node"}, {ValueRole, "value"}, {KeyRole, "key"}};
}

QVariant OpenUINodeList::get(int index) const {
    if (index < 0 || index >= count()) return {};
    const Item& it = items_[static_cast<std::size_t>(index)];
    return it.node ? QVariant::fromValue<QObject*>(it.node.data()) : it.value;
}

QVariantList OpenUINodeList::toArray() const {
    QVariantList out;
    for (int i = 0; i < count(); ++i) out.push_back(get(i));
    return out;
}

void OpenUINodeList::setItems(std::vector<Item> next) {
    const int before = count();
    // 1. Remove rows whose key is gone (back to front).
    std::unordered_map<std::string, std::size_t> nextIndex;
    for (std::size_t i = 0; i < next.size(); ++i) nextIndex.emplace(next[i].key.toStdString(), i);
    for (int i = count() - 1; i >= 0; --i) {
        if (nextIndex.count(items_[static_cast<std::size_t>(i)].key.toStdString())) continue;
        beginRemoveRows({}, i, i);
        items_.erase(items_.begin() + i);
        endRemoveRows();
    }
    // 2. Walk the target order: move or insert each key into place, update changed rows.
    for (std::size_t i = 0; i < next.size(); ++i) {
        const int row = static_cast<int>(i);
        int at = -1;
        for (int j = row; j < count(); ++j)
            if (items_[static_cast<std::size_t>(j)].key == next[i].key) {
                at = j;
                break;
            }
        if (at < 0) {
            beginInsertRows({}, row, row);
            items_.insert(items_.begin() + row, next[i]);
            endInsertRows();
            continue;
        }
        if (at != row) {
            beginMoveRows({}, at, at, {}, row);
            Item moved = std::move(items_[static_cast<std::size_t>(at)]);
            items_.erase(items_.begin() + at);
            items_.insert(items_.begin() + row, std::move(moved));
            endMoveRows();
        }
        Item& cur = items_[i];
        const bool nodeChanged = cur.node != next[i].node;
        const bool valueChanged = !nodeChanged && !cur.node &&
                                  !(cur.value.metaType() == next[i].value.metaType() && cur.value == next[i].value);
        if (nodeChanged || valueChanged) {
            cur.node = next[i].node;
            cur.value = next[i].value;
            const QModelIndex idx = index(row);
            emit dataChanged(idx, idx);
        }
    }
    if (count() != before) emit countChanged();
    emit itemsChanged();
}

// ─── NodeModel ───

namespace {
QObject* objectOf(const QVariant& v) {
    if (v.metaType() == QMetaType::fromType<QJSValue>()) return v.value<QJSValue>().toQObject();
    return v.value<QObject*>();
}
}  // namespace

QVariant OpenUINodeModel::of(const QVariant& value) const {
    if (QObject* o = objectOf(value)) {
        if (qobject_cast<OpenUINodeList*>(o)) return QVariant::fromValue(o);
        if (qobject_cast<OpenUINode*>(o)) return QVariantList{QVariant::fromValue(o)};
        return QVariantList{};
    }
    return nodes(value);
}

QVariantList OpenUINodeModel::nodes(const QVariant& value) const {
    if (QObject* o = objectOf(value)) {
        if (auto* l = qobject_cast<OpenUINodeList*>(o)) return l->toArray();
        if (qobject_cast<OpenUINode*>(o)) return {QVariant::fromValue(o)};
        return {};
    }
    QVariantList out;
    const QVariantList list = value.metaType() == QMetaType::fromType<QJSValue>()
                                  ? value.value<QJSValue>().toVariant().toList()
                                  : value.toList();
    for (const auto& x : list)
        if (qobject_cast<OpenUINode*>(objectOf(x))) out << x;
    return out;
}

bool OpenUINodeModel::isNode(const QVariant& value) const {
    return qobject_cast<OpenUINode*>(objectOf(value)) != nullptr;
}
