// SPDX-License-Identifier: MIT
// Kate plugin: live syntax checking for Siemens SCL documents.
//  * red / orange wavy underline on the problem
//  * error / warning icon in the icon border
//  * tooltip with the message when hovering
//  * "SCL Problems" tool view listing all problems of the active document (click to jump)
#include "sclchecker.h"

#include <KLocalizedString>
#include <KPluginFactory>
#include <KTextEditor/Attribute>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/MainWindow>
#include <KTextEditor/MovingRange>
#include <KTextEditor/Plugin>
#include <KTextEditor/TextHintInterface>
#include <KTextEditor/View>

#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QPointer>
#include <QTextCharFormat>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <memory>
#include <vector>

namespace
{
const QString kHighlightingMode = QStringLiteral("SCL (Siemens)");
constexpr auto kErrorMark = KTextEditor::Document::markType30;
constexpr auto kWarningMark = KTextEditor::Document::markType29;
constexpr int kDelayMs = 500;

bool isSclDocument(KTextEditor::Document *doc)
{
    if (doc->highlightingMode() == kHighlightingMode) {
        return true;
    }
    const QString path = doc->url().path().toLower();
    return path.endsWith(QLatin1String(".scl")) || path.endsWith(QLatin1String(".udt"));
}
}

// ---------------------------------------------------------------------------
// Per-document state: runs the checker and owns the highlight ranges / marks
// ---------------------------------------------------------------------------
class SclDocumentChecker : public QObject
{
    Q_OBJECT
public:
    struct Item {
        Scl::Diagnostic diag;
        std::unique_ptr<KTextEditor::MovingRange> range;
    };

    explicit SclDocumentChecker(KTextEditor::Document *doc)
        : QObject(doc)
        , m_doc(doc)
    {
        m_timer.setSingleShot(true);
        m_timer.setInterval(kDelayMs);
        connect(&m_timer, &QTimer::timeout, this, &SclDocumentChecker::run);
        connect(doc, &KTextEditor::Document::textChanged, this, [this] { m_timer.start(); });
        connect(doc, &KTextEditor::Document::highlightingModeChanged, this, [this] { m_timer.start(); });
        connect(doc, &KTextEditor::Document::reloaded, this, [this] { m_timer.start(); });
        connect(doc, &KTextEditor::Document::documentUrlChanged, this, [this] { m_timer.start(); });
        connect(doc, &KTextEditor::Document::aboutToInvalidateMovingInterfaceContent, this, &SclDocumentChecker::clear);
        connect(doc, &KTextEditor::Document::aboutToDeleteMovingInterfaceContent, this, &SclDocumentChecker::clear);
        connect(doc, &KTextEditor::Document::aboutToClose, this, &SclDocumentChecker::clear);

        doc->setMarkDescription(kErrorMark, i18n("SCL error"));
        doc->setMarkIcon(kErrorMark, QIcon::fromTheme(QStringLiteral("data-error")));
        doc->setMarkDescription(kWarningMark, i18n("SCL warning"));
        doc->setMarkIcon(kWarningMark, QIcon::fromTheme(QStringLiteral("data-warning")));

        m_timer.start(0);
    }

    // Moving ranges are released in clear(), triggered by aboutToDeleteMovingInterfaceContent
    // before the document goes away; never touch the document from the destructor.
    ~SclDocumentChecker() override = default;

    const std::vector<Item> &items() const
    {
        return m_items;
    }

    // current (moved) position of an item
    KTextEditor::Range rangeOf(const Item &it) const
    {
        return it.range ? it.range->toRange() : KTextEditor::Range(it.diag.line, it.diag.column, it.diag.line, it.diag.column + it.diag.length);
    }

    QString hintAt(const KTextEditor::Cursor &pos) const
    {
        QStringList msgs;
        for (const auto &it : m_items) {
            const KTextEditor::Range r = rangeOf(it);
            if (r.contains(pos) || r.end() == pos) {
                msgs << it.diag.message;
            }
        }
        return msgs.join(QLatin1Char('\n'));
    }

Q_SIGNALS:
    void updated(KTextEditor::Document *doc);

public Q_SLOTS:
    void clear()
    {
        if (m_items.empty() && m_markedLines.isEmpty()) {
            return;
        }
        m_items.clear();
        for (auto it = m_markedLines.cbegin(); it != m_markedLines.cend(); ++it) {
            m_doc->removeMark(it.key(), it.value());
        }
        m_markedLines.clear();
        Q_EMIT updated(m_doc);
    }

    void run()
    {
        clear();
        if (!isSclDocument(m_doc)) {
            Q_EMIT updated(m_doc);
            return;
        }
        const QList<Scl::Diagnostic> diags = Scl::check(m_doc->text());

        static KTextEditor::Attribute::Ptr errorAttr, warningAttr;
        if (!errorAttr) {
            errorAttr = KTextEditor::Attribute::Ptr(new KTextEditor::Attribute());
            errorAttr->setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
            errorAttr->setUnderlineColor(Qt::red);
            warningAttr = KTextEditor::Attribute::Ptr(new KTextEditor::Attribute());
            warningAttr->setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
            warningAttr->setUnderlineColor(QColor(0xf6, 0x74, 0x00));
        }

        for (const auto &d : diags) {
            int line = qBound(0, d.line, m_doc->lines() - 1);
            const int lineLen = m_doc->lineLength(line);
            int start = qMin(d.column, lineLen);
            int end = qMin(start + d.length, lineLen);
            if (start >= end) { // e.g. missing ';' at end of line: underline the last character
                start = qMax(0, lineLen - 1);
                end = lineLen;
            }
            Item item;
            item.diag = d;
            item.range.reset(m_doc->newMovingRange(KTextEditor::Range(line, start, line, end)));
            item.range->setAttribute(d.severity == Scl::Diagnostic::Error ? errorAttr : warningAttr);
            item.range->setZDepth(-90000.0);
            m_items.push_back(std::move(item));

            const uint mark = d.severity == Scl::Diagnostic::Error ? kErrorMark : kWarningMark;
            if (!(m_markedLines.value(line) & mark)) {
                m_doc->addMark(line, mark);
                m_markedLines[line] |= mark;
            }
        }
        Q_EMIT updated(m_doc);
    }

private:
    KTextEditor::Document *m_doc;
    QTimer m_timer;
    std::vector<Item> m_items;
    QHash<int, uint> m_markedLines;
};

// ---------------------------------------------------------------------------
// Plugin
// ---------------------------------------------------------------------------
class SclPlugin : public KTextEditor::Plugin
{
    Q_OBJECT
public:
    explicit SclPlugin(QObject *parent, const QVariantList & = QVariantList())
        : KTextEditor::Plugin(parent)
    {
    }

    QObject *createView(KTextEditor::MainWindow *mainWindow) override;

    SclDocumentChecker *checkerFor(KTextEditor::Document *doc)
    {
        if (!doc) {
            return nullptr;
        }
        auto it = m_checkers.find(doc);
        if (it != m_checkers.end() && it.value()) {
            return it.value();
        }
        auto *c = new SclDocumentChecker(doc);
        m_checkers.insert(doc, c);
        connect(doc, &QObject::destroyed, this, [this, doc] { m_checkers.remove(doc); });
        connect(c, &SclDocumentChecker::updated, this, &SclPlugin::documentChecked);
        return c;
    }

Q_SIGNALS:
    void documentChecked(KTextEditor::Document *doc);

private:
    QHash<KTextEditor::Document *, QPointer<SclDocumentChecker>> m_checkers;
};

// ---------------------------------------------------------------------------
// Per main window: tool view + tooltips
// ---------------------------------------------------------------------------
class SclPluginView : public QObject, public KTextEditor::TextHintProvider
{
    Q_OBJECT
public:
    SclPluginView(SclPlugin *plugin, KTextEditor::MainWindow *mainWindow)
        : QObject(mainWindow)
        , m_plugin(plugin)
        , m_mainWindow(mainWindow)
    {
        m_toolView.reset(mainWindow->createToolView(plugin,
                                                    QStringLiteral("kate_scl_problems"),
                                                    KTextEditor::MainWindow::Bottom,
                                                    QIcon::fromTheme(QStringLiteral("dialog-warning")),
                                                    i18n("SCL Problems")));
        auto *layout = new QVBoxLayout(m_toolView.get());
        layout->setContentsMargins(0, 0, 0, 0);
        m_tree = new QTreeWidget(m_toolView.get());
        m_tree->setColumnCount(3);
        m_tree->setHeaderLabels({i18n("Line"), i18n("Column"), i18n("Problem")});
        m_tree->setRootIsDecorated(false);
        m_tree->setUniformRowHeights(true);
        m_tree->header()->setStretchLastSection(true);
        layout->addWidget(m_tree);
        connect(m_tree, &QTreeWidget::itemActivated, this, &SclPluginView::jumpTo);
        connect(m_tree, &QTreeWidget::itemClicked, this, &SclPluginView::jumpTo);

        connect(mainWindow, &KTextEditor::MainWindow::viewCreated, this, &SclPluginView::attachView);
        connect(mainWindow, &KTextEditor::MainWindow::viewChanged, this, [this] { refresh(); });
        connect(plugin, &SclPlugin::documentChecked, this, [this](KTextEditor::Document *doc) {
            KTextEditor::View *v = m_mainWindow->activeView();
            if (v && v->document() == doc) {
                refresh();
            }
        });
        const auto views = mainWindow->views();
        for (KTextEditor::View *v : views) {
            attachView(v);
        }
        refresh();
    }

    ~SclPluginView() override
    {
        for (const auto &v : std::as_const(m_views)) {
            if (v) {
                v->unregisterTextHintProvider(this);
            }
        }
    }

    QString textHint(KTextEditor::View *view, const KTextEditor::Cursor &position) override
    {
        SclDocumentChecker *c = m_plugin->checkerFor(view->document());
        return c ? c->hintAt(position) : QString();
    }

private:
    void attachView(KTextEditor::View *view)
    {
        if (!view || m_views.contains(view)) {
            return;
        }
        m_plugin->checkerFor(view->document());
        view->registerTextHintProvider(this);
        m_views.append(view);
    }

    void refresh()
    {
        m_tree->clear();
        KTextEditor::View *v = m_mainWindow->activeView();
        if (!v) {
            return;
        }
        SclDocumentChecker *c = m_plugin->checkerFor(v->document());
        if (!c) {
            return;
        }
        for (const auto &it : c->items()) {
            const KTextEditor::Range r = c->rangeOf(it);
            auto *row = new QTreeWidgetItem(m_tree);
            row->setText(0, QString::number(r.start().line() + 1));
            row->setText(1, QString::number(it.diag.column + 1));
            row->setText(2, it.diag.message);
            row->setIcon(2, QIcon::fromTheme(it.diag.severity == Scl::Diagnostic::Error ? QStringLiteral("data-error") : QStringLiteral("data-warning")));
            row->setData(0, Qt::UserRole, r.start().line());
            row->setData(1, Qt::UserRole, r.start().column());
        }
        m_tree->resizeColumnToContents(0);
        m_tree->resizeColumnToContents(1);
    }

    void jumpTo(QTreeWidgetItem *item)
    {
        KTextEditor::View *v = m_mainWindow->activeView();
        if (!v || !item) {
            return;
        }
        v->setCursorPosition(KTextEditor::Cursor(item->data(0, Qt::UserRole).toInt(), item->data(1, Qt::UserRole).toInt()));
        v->setFocus();
    }

    SclPlugin *m_plugin;
    KTextEditor::MainWindow *m_mainWindow;
    std::unique_ptr<QWidget> m_toolView;
    QTreeWidget *m_tree = nullptr;
    QList<QPointer<KTextEditor::View>> m_views;
};

QObject *SclPlugin::createView(KTextEditor::MainWindow *mainWindow)
{
    return new SclPluginView(this, mainWindow);
}

K_PLUGIN_FACTORY_WITH_JSON(SclPluginFactory, "sclplugin.json", registerPlugin<SclPlugin>();)

#include "sclplugin.moc"
