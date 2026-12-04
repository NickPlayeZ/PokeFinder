/*
 * This file is part of PokéFinder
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

#include "AdjacentSeeds.hpp"
#include "ui_AdjacentSeeds.h"
#include <Core/Enum/Buttons.hpp>
#include <Core/Enum/Game.hpp>
#include <Core/Gen5/Profile5.hpp>
#include <Core/Gen5/Tools/AdjacentSeedsCalculator.hpp>
#include <Core/RNG/LCRNG64.hpp>
#include <Core/Util/DateTime.hpp>
#include <Core/Util/Translator.hpp>
#include <Form/Gen5/Profile/ProfileManager5.hpp>
#include <Form/Util/AdvanceFinder.hpp>
#include <Form/Util/IVCalculator.hpp>
#include <Model/Gen5/AdjacentSeedsModel.hpp>
#include <Model/SortFilterProxyModel.hpp>
#include <QMetaMethod>
#include <QSet>
#include <QSettings>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <algorithm>

static const QString settingPrefix = QStringLiteral("adjacentSeeds");

class TargetRowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.data(Qt::UserRole).toBool())
        {
            option->font.setBold(true);
        }
    }
};

AdjacentSeeds::AdjacentSeeds(QWidget *parent) : QWidget(parent), ui(new Ui::AdjacentSeeds)
{
    ui->setupUi(this);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_DeleteOnClose);

    ui->profileDisplay->setup(settingPrefix, Game::Gen5);

    model = new AdjacentSeedsModel(ui->tableView);
    proxyModel = new SortFilterProxyModel(ui->tableView, model);
    ui->tableView->setModel(proxyModel);
    ui->tableView->setItemDelegate(new TargetRowDelegate(ui->tableView));

    ui->checkListKeypresses->setFull(false);
    for (int i = 0; i < 12; i++)
    {
        ui->checkListKeypresses->addItem(Translator::getKeypress(i), 1 << i);
    }

    ui->textBoxMinIVAdvance->setValues(InputType::Advance32Bit);
    ui->textBoxMaxIVAdvance->setValues(InputType::Advance32Bit);
    ui->textBoxOtherVCount->setValues(0, 0xff, 2, 16);

    ui->ivFilter->setOrientation(Qt::Horizontal);

    QSettings setting;
    setting.beginGroup(settingPrefix);
    ui->spinBoxSeconds->setValue(setting.value("seconds", ui->spinBoxSeconds->value()).toInt());
    ui->checkBoxTwoVCounts->setChecked(setting.value("useTwoVCounts", false).toBool());
    ui->textBoxOtherVCount->setText(setting.value("otherVCount", ui->textBoxOtherVCount->text()).toString());
    setting.endGroup();

    ui->labelOtherVCount->setEnabled(ui->checkBoxTwoVCounts->isChecked());
    ui->textBoxOtherVCount->setEnabled(ui->checkBoxTwoVCounts->isChecked());

    connect(ui->profileDisplay, &ProfileDisplay5::profileChanged, this, &AdjacentSeeds::profileChanged);
    connect(ui->profileDisplay, &ProfileDisplay5::profilesChanged, this, &AdjacentSeeds::profilesChanged);
    connect(ui->pushButtonGenerate, &QPushButton::clicked, this, &AdjacentSeeds::generate);
    connect(ui->pushButtonFindSeed, &QPushButton::clicked, this, &AdjacentSeeds::findSeed);
    connect(ui->comboBoxMethod, &QComboBox::currentIndexChanged, this, [this](int index) {
        const bool usesIVs = index != static_cast<int>(AdjacentSeedType::Other);
        ui->ivFilter->setEnabled(usesIVs);
        ui->labelMinIVAdvance->setEnabled(usesIVs);
        ui->textBoxMinIVAdvance->setEnabled(usesIVs);
        ui->labelMaxIVAdvance->setEnabled(usesIVs);
        ui->textBoxMaxIVAdvance->setEnabled(usesIVs);
    });
    connect(ui->checkBoxTwoVCounts, &QCheckBox::toggled, ui->labelOtherVCount, &QLabel::setEnabled);
    connect(ui->checkBoxTwoVCounts, &QCheckBox::toggled, ui->textBoxOtherVCount, &TextBox::setEnabled);
    connect(ui->comboBoxPreviewMode, &QComboBox::currentIndexChanged, this, &AdjacentSeeds::updatePreview);
    connect(ui->tableView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AdjacentSeeds::updatePreview);

    updateProfiles();
}

AdjacentSeeds::AdjacentSeeds(AdjacentSeedType type, Buttons buttons, const DateTime &dateTime, const Profile5 &profile, QWidget *parent) :
    AdjacentSeeds(parent)
{
    ui->comboBoxMethod->setCurrentIndex(static_cast<int>(type));
    ui->checkListKeypresses->setEnum(buttons);
    ui->profileDisplay->setProfile(profile);
    ui->dateTimeEdit->setDateTime(dateTime);
}

AdjacentSeeds::~AdjacentSeeds()
{
    QSettings setting;
    setting.beginGroup(settingPrefix);
    setting.setValue("seconds", ui->spinBoxSeconds->value());
    setting.setValue("minIVAdvance", ui->textBoxMinIVAdvance->text());
    setting.setValue("maxIVAdvance", ui->textBoxMaxIVAdvance->text());
    setting.setValue("useTwoVCounts", ui->checkBoxTwoVCounts->isChecked());
    setting.setValue("otherVCount", ui->textBoxOtherVCount->text());
    setting.endGroup();

    delete ui;
}

bool AdjacentSeeds::hasProfiles() const
{
    return ui->profileDisplay->hasProfiles();
}

void AdjacentSeeds::updateProfiles()
{
    ui->profileDisplay->updateProfiles();
}

void AdjacentSeeds::generate()
{
    const auto type = static_cast<AdjacentSeedType>(ui->comboBoxMethod->currentIndex());
    const bool usesIVs = type != AdjacentSeedType::Other;
    if (!currentProfile || (usesIVs && !ui->ivFilter->isValid()))
    {
        return;
    }

    ui->tableView->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    model->clearModel();

    u32 initialIVAdvance = usesIVs ? ui->textBoxMinIVAdvance->getUInt() : 0;
    u32 maxIVAdvance = usesIVs ? initialIVAdvance + ui->textBoxMaxIVAdvance->getUInt() : 0;
    int seconds = ui->spinBoxSeconds->value();
    auto minIVs = ui->ivFilter->getMinIVs();
    auto maxIVs = ui->ivFilter->getMaxIVs();
    auto buttons = ui->checkListKeypresses->getEnum<Buttons>();
    DateTime dateTime = ui->dateTimeEdit->getDateTime();

    std::vector<u8> vcounts { currentProfile->getVCount() };
    if (ui->checkBoxTwoVCounts->isChecked())
    {
        u8 otherVCount = ui->textBoxOtherVCount->getUChar();
        if (otherVCount != currentProfile->getVCount())
        {
            vcounts.emplace_back(otherVCount);
        }
    }

    auto states = AdjacentSeedsCalculator::generate(initialIVAdvance, maxIVAdvance, seconds, type, buttons, dateTime, minIVs, maxIVs,
                                                    vcounts, *currentProfile);
    generatedProfile = *currentProfile;
    model->addItems(states);
    ui->pushButtonFindSeed->setEnabled(proxyModel->rowCount() > 0);

    if (model->rowCount() > 0)
    {
        int targetRow = 0;
        for (int row = 0; row < model->rowCount(); row++)
        {
            const auto &state = model->getItem(row);
            if (state.isTarget())
            {
                targetRow = row;
                break;
            }
        }
        ui->tableView->selectRow(proxyModel->mapFromSource(model->index(targetRow, 0)).row());
    }

    updatePreview();
}

void AdjacentSeeds::findSeed()
{
    QSet<u64> seenSeeds;
    std::vector<AdvanceFinder::SeedCandidate> candidates;
    for (int row = 0; row < proxyModel->rowCount(); row++)
    {
        const QModelIndex index = proxyModel->index(row, 0);
        const auto &state = model->getItem(proxyModel->mapToSource(index).row());
        const u64 seed = state.getSeed();
        if (seenSeeds.contains(seed))
        {
            continue;
        }
        seenSeeds.insert(seed);

        auto &candidate = candidates.emplace_back();
        candidate.index = index;
        candidate.seed = seed;
        candidate.initialAdvance = state.getPIDAdvance();
        BWRNG chatotRng(seed, candidate.initialAdvance);
        BWRNG needleRng = chatotRng;
        for (int i = 0; i < AdvanceFinder::SeedCandidate::previewCount; i++)
        {
            candidate.pitches[i] = chatotRng.nextUInt(0x1fff) / 82;
            candidate.needles[i] = needleRng.nextUInt(8);
        }
    }

    if (candidates.empty() || !generatedProfile)
    {
        return;
    }

    auto *finder = new AdvanceFinder(proxyModel, ui->tableView, &*generatedProfile, this, std::move(candidates));
    if (isSignalConnected(QMetaMethod::fromSignal(&AdjacentSeeds::highlightInGenerator)))
    {
        std::array destinations {
            std::pair(tr("Eggs"), GeneratorTarget::Eggs),
            std::pair(tr("Event"), GeneratorTarget::Event),
            std::pair(tr("Hidden Grotto Pokémon"), GeneratorTarget::HiddenGrottoPokemon),
            std::pair(tr("Hidden Grotto Spawn"), GeneratorTarget::HiddenGrottoSpawn),
            std::pair(tr("Phenomenon"), GeneratorTarget::Phenomenon),
            std::pair(tr("Pickup"), GeneratorTarget::Pickup),
            std::pair(tr("Static"), GeneratorTarget::Static),
            std::pair(tr("White Forest Items"), GeneratorTarget::WhiteForestItems),
            std::pair(tr("Wild"), GeneratorTarget::Wild)
        };
        std::ranges::sort(destinations, [](const auto &left, const auto &right) {
            return QString::localeAwareCompare(left.first, right.first) < 0;
        });

        QStringList labels;
        for (const auto &destination : destinations)
        {
            labels.append(destination.first);
        }
        finder->enableGeneratorHighlight(labels);
        connect(finder, &AdvanceFinder::highlightInGenerator, this,
                [this, destinations, profile = *generatedProfile](int index, u64 seed, u32 first, u32 last) {
                    emit highlightInGenerator(destinations[index].second, profile, seed, first, last);
                });
    }
    connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, finder, &QWidget::close);
    finder->show();
}

void AdjacentSeeds::profileChanged(const Profile5 &profile)
{
    currentProfile = &profile;
}

void AdjacentSeeds::updatePreview()
{
    constexpr u32 chatotIndex = 0;
    constexpr u32 previewCount = 25;

    if (model->rowCount() == 0)
    {
        ui->lineEditPreview->clear();
        return;
    }

    QModelIndex index = ui->tableView->selectionModel()->currentIndex();
    if (!index.isValid())
    {
        ui->lineEditPreview->clear();
        return;
    }

    index = proxyModel->mapToSource(index);
    const auto &state = model->getItem(index.row());
    std::string preview = AdjacentSeedsCalculator::previewPRNG(state.getSeed(), state.getPIDAdvance(), previewCount,
                                                               ui->comboBoxPreviewMode->currentIndex() == chatotIndex);

    ui->lineEditPreview->setText(QString::fromStdString(preview));
    ui->lineEditPreview->setCursorPosition(0);
}
