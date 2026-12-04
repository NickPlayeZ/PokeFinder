/*
 * This file is part of PokeFinder
 * Copyright (C) 2017-2024 by Admiral_Fish, bumba, and EzPzStreamz
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include "AdvanceFinder.hpp"
#include "ui_AdvanceFinder.h"
#include <Core/Enum/Game.hpp>
#include <Core/Parents/Profile.hpp>
#include <Core/Util/AdvanceSearcher.hpp>
#include <Core/Util/Translator.hpp>
#include <Core/Util/Utilities.hpp>
#include <Model/Gen4/IRNGProvider4.hpp>
#include <Model/Gen5/IRNGProvider5.hpp>
#include <Model/IndexFilterProxyModel.hpp>
#include <QAction>
#include <QItemSelectionModel>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>
#include <QTabBar>
#include <QTextCursor>
#include <algorithm>
#include <array>

static QString getChatotTokenText(AdvanceSearcher::ChatotToken token)
{
    using ChatotToken = AdvanceSearcher::ChatotToken;
    switch (token)
    {
    case ChatotToken::High:
        return QStringLiteral("H");
    case ChatotToken::MidHigh:
        return QStringLiteral("MH");
    case ChatotToken::Mid:
        return QStringLiteral("M");
    case ChatotToken::MidLow:
        return QStringLiteral("ML");
    case ChatotToken::Low:
        return QStringLiteral("L");
    case ChatotToken::HighMidHigh:
        return QStringLiteral("H/MH");
    case ChatotToken::MidHighMid:
        return QStringLiteral("MH/M");
    case ChatotToken::MidMidLow:
        return QStringLiteral("M/ML");
    case ChatotToken::MidLowLow:
        return QStringLiteral("ML/L");
    case ChatotToken::HighMidHighMid:
        return QStringLiteral("H/MH/M");
    case ChatotToken::MidMidLowLow:
        return QStringLiteral("M/ML/L");
    case ChatotToken::HigherThanLast:
        return QStringLiteral("H+");
    case ChatotToken::LowerThanLast:
        return QStringLiteral("L-");
    case ChatotToken::Any:
        return QStringLiteral("A");
    }
    return { };
}

AdvanceFinder::AdvanceFinder(QAbstractItemModel *sourceModel, QTableView *sourceTableView, const Profile *profile, QWidget *parent,
                             std::vector<SeedCandidate> candidates) :
    QDialog(parent), ui(new Ui::AdvanceFinder), sourceTableView(sourceTableView), seedCandidates(std::move(candidates))
{
    ui->setupUi(this);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_DeleteOnClose);

    model = new IndexFilterProxyModel(ui->tableView, sourceModel);
    ui->tableView->setModel(model);

    callChatot = dynamic_cast<IRNGProvider4 *>(sourceModel);
    chatotNeedle = dynamic_cast<IRNGProvider5 *>(sourceModel);

    if (callChatot == nullptr || (profile->getVersion() & Game::HGSS) == Game::None)
    {
        ui->tabWidget->setTabVisible(ui->tabWidget->indexOf(ui->tabCalls), false);
    }

    if (callChatot == nullptr && chatotNeedle == nullptr && seedCandidates.empty())
    {
        ui->tabWidget->setTabVisible(ui->tabWidget->indexOf(ui->tabChatot), false);
    }

    if (chatotNeedle == nullptr && seedCandidates.empty())
    {
        ui->tabWidget->setTabVisible(ui->tabWidget->indexOf(ui->tabNeedles), false);
    }

    ui->textEditPreview->setVisible(!seedCandidates.empty());
    ui->scrollBarPreview->setVisible(!seedCandidates.empty());
    if (!seedCandidates.empty())
    {
        ui->textEditPreview->setFixedHeight(ui->lineEditSequence->sizeHint().height());
        auto *textScroll = ui->textEditPreview->horizontalScrollBar();
        auto *previewScroll = ui->scrollBarPreview;
        previewScroll->setFixedHeight(10);
        previewScroll->setRange(textScroll->minimum(), textScroll->maximum());
        connect(textScroll, &QScrollBar::rangeChanged, this, [this, previewScroll](int min, int max) {
            previewScroll->setPageStep(ui->textEditPreview->viewport()->width());
            previewScroll->setRange(min, max);
        });
        connect(textScroll, &QScrollBar::valueChanged, previewScroll, &QScrollBar::setValue);
        connect(previewScroll, &QScrollBar::valueChanged, textScroll, &QScrollBar::setValue);
        setWindowTitle(tr("Find Seed"));
        ui->pushButtonJump->setText(tr("Jump to Result"));
        ui->tabWidget->setCurrentWidget(ui->tabChatot);
        connect(ui->tableView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AdvanceFinder::updateSeedPreview);
    }

    using ChatotToken = AdvanceSearcher::ChatotToken;
    const std::array<std::pair<QPushButton *, ChatotToken>, 14> chatotButtons
        = { { { ui->pushButtonHigh, ChatotToken::High },
              { ui->pushButtonMidHigh, ChatotToken::MidHigh },
              { ui->pushButtonMid, ChatotToken::Mid },
              { ui->pushButtonMidLow, ChatotToken::MidLow },
              { ui->pushButtonLow, ChatotToken::Low },
              { ui->pushButtonHighMidHigh, ChatotToken::HighMidHigh },
              { ui->pushButtonMidHighMid, ChatotToken::MidHighMid },
              { ui->pushButtonMidMidLow, ChatotToken::MidMidLow },
              { ui->pushButtonMidLowLow, ChatotToken::MidLowLow },
              { ui->pushButtonHighMidHighMid, ChatotToken::HighMidHighMid },
              { ui->pushButtonMidMidLowLow, ChatotToken::MidMidLowLow },
              { ui->pushButtonHigherThanLast, ChatotToken::HigherThanLast },
              { ui->pushButtonLowerThanLast, ChatotToken::LowerThanLast },
              { ui->pushButtonChatotAny, ChatotToken::Any } } };
    for (const auto &[button, token] : chatotButtons)
    {
        connect(button, &QPushButton::clicked, this, [this, token] { appendToken(getChatotTokenText(token), static_cast<u8>(token)); });
    }

    using NeedleToken = AdvanceSearcher::NeedleToken;
    const std::array<std::pair<QPushButton *, NeedleToken>, 9> needleButtons = { { { ui->pushButtonNeedle0, NeedleToken::Needle0 },
                                                                                   { ui->pushButtonNeedle1, NeedleToken::Needle1 },
                                                                                   { ui->pushButtonNeedle2, NeedleToken::Needle2 },
                                                                                   { ui->pushButtonNeedle3, NeedleToken::Needle3 },
                                                                                   { ui->pushButtonNeedle4, NeedleToken::Needle4 },
                                                                                   { ui->pushButtonNeedle5, NeedleToken::Needle5 },
                                                                                   { ui->pushButtonNeedle6, NeedleToken::Needle6 },
                                                                                   { ui->pushButtonNeedle7, NeedleToken::Needle7 },
                                                                                   { ui->pushButtonNeedleAny, NeedleToken::Any } } };
    for (const auto &[button, token] : needleButtons)
    {
        connect(button, &QPushButton::clicked, this, [this, button, token] { appendToken(button->text(), static_cast<u8>(token)); });
    }

    using CallToken = AdvanceSearcher::CallToken;
    connect(ui->pushButtonCallE, &QPushButton::clicked, this,
            [this] { appendToken(ui->pushButtonCallE->text(), static_cast<u8>(CallToken::E)); });
    connect(ui->pushButtonCallK, &QPushButton::clicked, this,
            [this] { appendToken(ui->pushButtonCallK->text(), static_cast<u8>(CallToken::K)); });
    connect(ui->pushButtonCallP, &QPushButton::clicked, this,
            [this] { appendToken(ui->pushButtonCallP->text(), static_cast<u8>(CallToken::P)); });
    connect(ui->radioButtonElm, &QRadioButton::clicked, this, &AdvanceFinder::elm);
    connect(ui->radioButtonIrwin, &QRadioButton::clicked, this, &AdvanceFinder::irwin);
    irwin();

    connect(ui->tabWidget, &QTabWidget::currentChanged, this, &AdvanceFinder::onModeChanged);
    connect(ui->lineEditSequence, &QLineEdit::textChanged, this, &AdvanceFinder::sequenceTextChanged);
    connect(ui->pushButtonJump, &QPushButton::clicked, this, &AdvanceFinder::jumpToAdvance);
    connect(ui->pushButtonRemove, &QPushButton::clicked, this, &AdvanceFinder::removeToken);
    connect(ui->pushButtonClear, &QPushButton::clicked, this, &AdvanceFinder::clearTokens);

    updateTabHeight();
    search();
}

AdvanceFinder::~AdvanceFinder()
{
    delete ui;
}

void AdvanceFinder::appendToken(const QString &tokenText, u8 token)
{
    tokens.emplace_back(token);

    QString text = ui->lineEditSequence->text();
    text += text.isEmpty() ? tokenText : ", " + tokenText;
    ui->lineEditSequence->setText(text);
}

void AdvanceFinder::removeToken()
{
    if (!tokens.empty())
    {
        tokens.pop_back();
    }

    QStringList text = ui->lineEditSequence->text().split(',', Qt::SkipEmptyParts);
    if (!text.isEmpty())
    {
        text.removeLast();
    }
    for (QString &token : text)
    {
        token = token.trimmed();
    }
    ui->lineEditSequence->setText(text.join(", "));
}

bool AdvanceFinder::parseTokens(const QString &text)
{
    tokens.clear();
    if (text.trimmed().isEmpty())
    {
        return true;
    }

    const QStringList inputTokens = text.split(',', Qt::KeepEmptyParts);
    for (const QString &input : inputTokens)
    {
        const QString value = input.trimmed();
        if (value.isEmpty())
        {
            tokens.clear();
            return false;
        }

        bool found = false;
        if (ui->tabWidget->currentWidget() == ui->tabCalls)
        {
            using CallToken = AdvanceSearcher::CallToken;
            const std::array<std::pair<const QPushButton *, CallToken>, 3> callButtons = {
                { { ui->pushButtonCallE, CallToken::E }, { ui->pushButtonCallK, CallToken::K }, { ui->pushButtonCallP, CallToken::P } }
            };
            for (const auto &[button, token] : callButtons)
            {
                if (value.compare(button->text(), Qt::CaseInsensitive) == 0)
                {
                    tokens.emplace_back(static_cast<u8>(token));
                    found = true;
                    break;
                }
            }
        }
        else if (ui->tabWidget->currentWidget() == ui->tabChatot)
        {
            using ChatotToken = AdvanceSearcher::ChatotToken;
            constexpr std::array<ChatotToken, 14> chatotTokens
                = { ChatotToken::High,           ChatotToken::MidHigh,      ChatotToken::Mid,
                    ChatotToken::MidLow,         ChatotToken::Low,          ChatotToken::HighMidHigh,
                    ChatotToken::MidHighMid,     ChatotToken::MidMidLow,    ChatotToken::MidLowLow,
                    ChatotToken::HighMidHighMid, ChatotToken::MidMidLowLow, ChatotToken::HigherThanLast,
                    ChatotToken::LowerThanLast,  ChatotToken::Any };
            for (ChatotToken token : chatotTokens)
            {
                if (value.compare(getChatotTokenText(token), Qt::CaseInsensitive) == 0)
                {
                    tokens.emplace_back(static_cast<u8>(token));
                    found = true;
                    break;
                }
            }
        }
        else
        {
            using NeedleToken = AdvanceSearcher::NeedleToken;
            const std::array<std::pair<const QPushButton *, NeedleToken>, 9> needleButtons
                = { { { ui->pushButtonNeedle0, NeedleToken::Needle0 },
                      { ui->pushButtonNeedle1, NeedleToken::Needle1 },
                      { ui->pushButtonNeedle2, NeedleToken::Needle2 },
                      { ui->pushButtonNeedle3, NeedleToken::Needle3 },
                      { ui->pushButtonNeedle4, NeedleToken::Needle4 },
                      { ui->pushButtonNeedle5, NeedleToken::Needle5 },
                      { ui->pushButtonNeedle6, NeedleToken::Needle6 },
                      { ui->pushButtonNeedle7, NeedleToken::Needle7 },
                      { ui->pushButtonNeedleAny, NeedleToken::Any } } };
            for (const auto &[button, token] : needleButtons)
            {
                if (value.compare(button->text(), Qt::CaseInsensitive) == 0)
                {
                    tokens.emplace_back(static_cast<u8>(token));
                    found = true;
                    break;
                }
            }
        }

        if (!found)
        {
            tokens.clear();
            return false;
        }
    }

    return true;
}

void AdvanceFinder::clearTokens()
{
    tokens.clear();
    ui->lineEditSequence->clear();
}

void AdvanceFinder::elm()
{
    ui->labelKResponse->setText(tr("K - I expect there are some Pokémon in the Kanto region that I don't know. There are probably methods "
                                   "of evolution that I'm not familiar with yet. I should use that perspective and discover what I can!"));
    ui->labelEResponse->setText(tr("E - There are so many different ways that Pokémon evolve, aren't there?! Some "
                                   "Pokémon don't even evolve until they meet certain conditions first!"));
    ui->labelPResponse->setText(tr("P - It seems that Pokémon that have been infected with Pokérus level up "
                                   "better. We're not quite sure why..."));
}

void AdvanceFinder::irwin()
{
    ui->labelKResponse->setText(tr("K - I'm so glad you called! I was just about to call you, too! I guess we must be a good match!"));
    ui->labelEResponse->setText(tr("E - Hearing about your escapades rocks my soul! It sure does!"));
    ui->labelPResponse->setText(tr("P - How are you? What are you doing? Where are you? How many Badges do you have now? How much money "
                                   "have you saved? How's your mom? Have you got lots of Pokémon? Is it going to be sunny tomorrow? Arrgh, "
                                   "there's so much I want to chat about! This is going nowhere!"));
}

void AdvanceFinder::sequenceTextChanged(const QString &text)
{
    sequenceValid = parseTokens(text);
    search();
}

void AdvanceFinder::search()
{
    if (!seedCandidates.empty())
    {
        searchSeeds();
        return;
    }

    if (!sequenceValid)
    {
        model->setFilteredIndexes(QModelIndexList());
        ui->labelPossibleResults->setText(tr("Possible Results: 0"));
        return;
    }

    if (ui->tabWidget->currentWidget() == ui->tabChatot)
    {
        std::function<u8(int)> getter;
        if (callChatot)
        {
            getter = [this](int row) { return callChatot->getChatot(row); };
        }
        else
        {
            getter = [this](int row) { return chatotNeedle->getChatot(row); };
        }

        if (tokens.empty())
        {
            model->setFilteredIndexes(QModelIndexList());
            ui->labelPossibleResults->setText(tr("Possible Results: %1").arg(model->sourceModel()->rowCount()));
            return;
        }

        std::vector<int> matches = AdvanceSearcher::findChatotMatches(model->sourceModel()->rowCount(), tokens, getter);
        model->setFilteredIndexes(matches.size() <= 5 ? matches : std::vector<int>());
        ui->labelPossibleResults->setText(tr("Possible Results: %1").arg(matches.size()));
        return;
    }

    AdvanceSearcher::Sequence sequence;
    std::function<u8(int)> getter;
    if (ui->tabWidget->currentWidget() == ui->tabCalls)
    {
        sequence = AdvanceSearcher::getCallSequence(tokens);
        getter = [this](int row) { return callChatot->getCall(row); };
    }
    else
    {
        sequence = AdvanceSearcher::getNeedleSequence(tokens);
        getter = [this](int row) { return chatotNeedle->getNeedle(row); };
    }

    if (sequence.empty())
    {
        model->setFilteredIndexes(QModelIndexList());
        ui->labelPossibleResults->setText(tr("Possible Results: %1").arg(model->sourceModel()->rowCount()));
        return;
    }

    std::vector<int> matches = AdvanceSearcher::findMatches(model->sourceModel()->rowCount(), sequence, getter);

    model->setFilteredIndexes(matches.size() <= 5 ? matches : std::vector<int>());
    ui->labelPossibleResults->setText(tr("Possible Results: %1").arg(matches.size()));
}

static std::vector<int> findSeedMatches(const AdvanceFinder::SeedCandidate &candidate, const std::vector<u8> &tokens,
                                        const AdvanceSearcher::Sequence &needleSequence, bool useNeedles)
{
    const auto &values = useNeedles ? candidate.needles : candidate.pitches;
    const auto getter = [&values](int row) { return values[row]; };
    if (useNeedles)
    {
        return AdvanceSearcher::findMatches(AdvanceFinder::SeedCandidate::previewCount, needleSequence, getter);
    }
    return AdvanceSearcher::findChatotMatches(AdvanceFinder::SeedCandidate::previewCount, tokens, getter);
}

void AdvanceFinder::enableGeneratorHighlight(const QStringList &destinations)
{
    auto *menu = new QMenu(tr("Highlight in Generator"), ui->tableView);
    ui->tableView->addAction(menu->menuAction());
    ui->tableView->setPrimaryAction(menu->menuAction());
    for (int i = 0; i < destinations.size(); i++)
    {
        auto *action = menu->addAction(destinations[i]);
        connect(action, &QAction::triggered, this, [this, i] {
            const auto *candidate = selectedSeedCandidate();
            if (candidate == nullptr)
            {
                return;
            }
            if (const auto match = firstSeedMatch(*candidate))
            {
                const auto [first, last] = *match;
                emit highlightInGenerator(i, candidate->seed, candidate->initialAdvance + first, candidate->initialAdvance + last);
            }
        });
    }
}

const AdvanceFinder::SeedCandidate *AdvanceFinder::selectedSeedCandidate() const
{
    const QModelIndex current = ui->tableView->currentIndex();
    const QPersistentModelIndex sourceIndex(model->mapToSource(current.siblingAtColumn(0)));
    if (!sourceIndex.isValid())
    {
        return nullptr;
    }
    const auto candidate = std::ranges::find(seedCandidates, sourceIndex, &SeedCandidate::index);
    return candidate == seedCandidates.end() ? nullptr : &*candidate;
}

std::optional<std::pair<int, int>> AdvanceFinder::firstSeedMatch(const SeedCandidate &candidate) const
{
    if (!sequenceValid || tokens.empty())
    {
        return std::nullopt;
    }
    const bool useNeedles = ui->tabWidget->currentWidget() == ui->tabNeedles;
    const auto needleSequence = useNeedles ? AdvanceSearcher::getNeedleSequence(tokens) : AdvanceSearcher::Sequence {};
    const auto matches = findSeedMatches(candidate, tokens, needleSequence, useNeedles);
    if (matches.empty())
    {
        return std::nullopt;
    }
    return std::pair(matches.front() - static_cast<int>(tokens.size()) + 1, matches.front());
}

void AdvanceFinder::searchSeeds()
{
    const bool useNeedles = ui->tabWidget->currentWidget() == ui->tabNeedles;
    const auto needleSequence = useNeedles ? AdvanceSearcher::getNeedleSequence(tokens) : AdvanceSearcher::Sequence {};

    int count = 0;
    QModelIndexList matches;
    if (sequenceValid)
    {
        for (const auto &candidate : seedCandidates)
        {
            if (!candidate.index.isValid()
                || (!tokens.empty() && findSeedMatches(candidate, tokens, needleSequence, useNeedles).empty()))
            {
                continue;
            }

            if (++count <= 5 && !tokens.empty())
            {
                matches.append(candidate.index);
            }
        }
    }

    if (count > 5)
    {
        matches.clear();
    }
    model->setFilteredIndexes(matches);
    ui->labelPossibleResults->setText(tr("Possible Seeds: %1").arg(count));
    updateSeedPreview();
}

void AdvanceFinder::updateSeedPreview()
{
    auto *previewEdit = ui->textEditPreview;
    previewEdit->setExtraSelections({});
    const auto *candidate = selectedSeedCandidate();
    if (candidate == nullptr)
    {
        previewEdit->clear();
        return;
    }

    const bool useNeedles = ui->tabWidget->currentWidget() == ui->tabNeedles;
    const auto &values = useNeedles ? candidate->needles : candidate->pitches;
    QStringList preview;
    for (u8 value : values)
    {
        preview.append(QString::fromStdString(useNeedles ? Translator::getNeedle(value) : Utilities5::getChatot(value)));
    }
    const QString separator = QStringLiteral(", ");
    auto *scrollBar = previewEdit->horizontalScrollBar();
    const int scrollPosition = scrollBar->value();
    previewEdit->setPlainText(preview.join(separator));
    scrollBar->setValue(scrollPosition);
    const auto match = firstSeedMatch(*candidate);
    if (!match)
    {
        return;
    }

    const auto [first, last] = *match;
    const int count = last - first + 1;
    const int start = first == 0 ? 0 : preview.mid(0, first).join(separator).size() + separator.size();
    const int end = start + preview.mid(first, count).join(separator).size();

    QTextEdit::ExtraSelection mark;
    mark.cursor = previewEdit->textCursor();
    mark.cursor.setPosition(start);
    mark.cursor.setPosition(end, QTextCursor::KeepAnchor);
    mark.format.setBackground(previewEdit->palette().highlight());
    mark.format.setForeground(previewEdit->palette().highlightedText());
    previewEdit->setExtraSelections({ mark });
}

void AdvanceFinder::jumpToAdvance()
{
    int row = ui->tableView->currentIndex().row();
    if (row < 0)
    {
        return;
    }

    QModelIndex proxyIndex = model->index(row, 0);
    QModelIndex sourceIndex = model->mapToSource(proxyIndex);

    sourceTableView->setCurrentIndex(sourceIndex);
    sourceTableView->selectRow(sourceIndex.row());
    sourceTableView->scrollTo(sourceIndex, QAbstractItemView::PositionAtCenter);
    sourceTableView->setFocus();
}

void AdvanceFinder::onModeChanged()
{
    updateTabHeight();
    tokens.clear();
    sequenceValid = true;
    ui->lineEditSequence->clear();
    search();
}

void AdvanceFinder::updateTabHeight()
{
    QWidget *page = ui->tabWidget->currentWidget();
    QTabBar *tabBar = ui->tabWidget->findChild<QTabBar *>();
    if (page != nullptr && tabBar != nullptr)
    {
        const int frame = ui->tabWidget->style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, ui->tabWidget);
        ui->tabWidget->setMaximumHeight(page->sizeHint().height() + tabBar->sizeHint().height() + 2 * frame);
        ui->tabWidget->updateGeometry();
    }
}
