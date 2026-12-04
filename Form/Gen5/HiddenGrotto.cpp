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

#include "HiddenGrotto.hpp"
#include "ui_HiddenGrotto.h"
#include <Core/Enum/Game.hpp>
#include <Core/Enum/Lead.hpp>
#include <Core/Enum/PassPower.hpp>
#include <Core/Gen5/Encounters5.hpp>
#include <Core/Gen5/Generators/HiddenGrottoGenerator.hpp>
#include <Core/Gen5/HiddenGrottoArea.hpp>
#include <Core/Gen5/IVCache.hpp>
#include <Core/Gen5/Keypresses.hpp>
#include <Core/Gen5/Profile5.hpp>
#include <Core/Gen5/SHA1Cache.hpp>
#include <Core/Gen5/Searchers/HiddenGrottoSearcher.hpp>
#include <Core/Gen5/Searchers/IVSearcher5.hpp>
#include <Core/Parents/PersonalInfo.hpp>
#include <Core/Parents/ProfileLoader.hpp>
#include <Core/Util/Translator.hpp>
#include <Form/Controls/CheckList.hpp>
#include <Form/Controls/ComboMenu.hpp>
#include <Form/Controls/Controls.hpp>
#include <Form/Gen5/Profile/ProfileManager5.hpp>
#include <Form/Gen5/Tools/AdjacentSeeds.hpp>
#include <Form/Gen5/ResultToGenerator.hpp>
#include <Form/Util/AdvanceFinder.hpp>
#include <Model/Gen5/HiddenGrottoModel.hpp>
#include <Model/SortFilterProxyModel.hpp>
#include <QAction>
#include <QFileDialog>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>
#include <algorithm>
#include <vector>

template <size_t size>
static bool hasUnchecked(const std::array<bool, size> &values)
{
    return std::ranges::find(values, false) != values.end();
}

static const QString settingPrefix = QStringLiteral("hiddenGrotto");

static std::vector<std::pair<u8, QString>> getSortedPokemonSlots(const HiddenGrottoArea &area, Game version)
{
    std::vector<std::pair<u8, QString>> pokemonSlots;
    std::vector<u16> species;
    for (u8 group = 0; group < 4; group++)
    {
        for (u8 slot = 0; slot < 3; slot++)
        {
            auto pokemon = area.getPokemon(group, slot, version);
            u16 specie = pokemon.getSpecie();
            if (std::ranges::find(species, specie) == species.end())
            {
                species.emplace_back(specie);
                pokemonSlots.emplace_back(group * 3 + slot, QString::fromStdString(Translator::getSpecie(specie)));
            }
        }
    }

    std::ranges::sort(pokemonSlots, [](const auto &left, const auto &right) {
        return QString::localeAwareCompare(left.second, right.second) < 0;
    });

    return pokemonSlots;
}

static HiddenGrottoSlot getPokemonSlot(const HiddenGrottoArea &area, u8 slot, Game version)
{
    return area.getPokemon(slot / 3, slot % 3, version);
}

static void updatePokemonList(ComboBox *comboBox, const HiddenGrottoArea &area, Game version)
{
    comboBox->clear();
    for (const auto &[slot, name] : getSortedPokemonSlots(area, version))
    {
        comboBox->addItem(name, slot);
    }
}

static std::vector<u8> getCheckedUChars(const CheckList *checkList)
{
    auto data = checkList->getCheckedData();
    std::vector<u8> values;
    values.reserve(data.size());
    for (u16 value : data)
    {
        values.emplace_back(value);
    }
    return values;
}

static std::vector<PassPower> getCheckedPassPowers(const ComboMenu *comboMenu)
{
    auto data = comboMenu->getCheckedData();
    std::vector<PassPower> values;
    values.reserve(data.size());
    for (int value : data)
    {
        values.emplace_back(static_cast<PassPower>(value));
    }
    return values;
}

static bool hasGrottoPower(const std::vector<PassPower> &powers)
{
    return std::ranges::find_if(powers, [](PassPower power) { return power != PassPower::None; }) != powers.end();
}

HiddenGrotto::HiddenGrotto(QWidget *parent) :
    QWidget(parent), ui(new Ui::HiddenGrotto), ivCache(nullptr), currentProfile(nullptr), shaCache(nullptr),
    encounter(Encounters5::getHiddenGrottoEncounters())
{
    ui->setupUi(this);
    setAttribute(Qt::WA_QuitOnClose, false);

    ui->profileDisplay->setup(settingPrefix, Game::BW2);
    ui->profileDisplay->setIDsEditable(false);

    grottoGeneratorModel = new HiddenGrottoSlotGeneratorModel5(ui->tableViewGrottoGenerator);
    ui->tableViewGrottoGenerator->setModel(grottoGeneratorModel);

    grottoSearcherModel = new HiddenGrottoSlotSearcherModel5(ui->tableViewGrottoSearcher);
    grottoProxyModel = new SortFilterProxyModel(ui->tableViewGrottoSearcher, grottoSearcherModel);
    grottoProxyModel->setSortRole(Qt::UserRole);
    ui->tableViewGrottoSearcher->setModel(grottoProxyModel);

    ui->textBoxGrottoGeneratorSeed->setValues(InputType::Seed64Bit);
    ui->textBoxGrottoGeneratorInitialAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxGrottoGeneratorMaxAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxGrottoGeneratorOffset->setValues(InputType::Advance32Bit);

    ui->textBoxGrottoSearcherInitialAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxGrottoSearcherMaxAdvances->setValues(InputType::Advance32Bit);

    ui->comboBoxGrottoGeneratorGrottoPower->setup({ toInt(PassPower::None), toInt(PassPower::Level1), toInt(PassPower::Level2),
                                                    toInt(PassPower::Level3), toInt(PassPower::LevelS) });

    ui->comboBoxGrottoSearcherGrottoPower->setMultiSelect(true);
    ui->comboBoxGrottoSearcherGrottoPower->addAction(tr("None"), toInt(PassPower::None));
    ui->comboBoxGrottoSearcherGrottoPower->addAction(tr("Grotto Power ↑"), toInt(PassPower::Level1));
    ui->comboBoxGrottoSearcherGrottoPower->addAction(tr("Grotto Power ↑↑"), toInt(PassPower::Level2));
    ui->comboBoxGrottoSearcherGrottoPower->addAction(tr("Grotto Power ↑↑↑"), toInt(PassPower::Level3));
    ui->comboBoxGrottoSearcherGrottoPower->addAction(tr("Grotto Power S"), toInt(PassPower::LevelS));
    ui->comboBoxGrottoSearcherGrottoPower->setCheckedData({ toInt(PassPower::None) });
    ui->comboBoxGrottoSearcherGrottoPower->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    ui->comboBoxGrottoGeneratorLocation->enableAutoComplete();
    ui->comboBoxGrottoSearcherLocation->enableAutoComplete();

    pokemonGeneratorModel = new HiddenGrottoGeneratorModel5(ui->tableViewPokemonGenerator);
    ui->tableViewPokemonGenerator->setModel(pokemonGeneratorModel);

    pokemonSearcherModel = new HiddenGrottoSearcherModel5(ui->tableViewPokemonSearcher);
    pokemonProxyModel = new SortFilterProxyModel(ui->tableViewPokemonSearcher, pokemonSearcherModel);
    ui->tableViewPokemonSearcher->setModel(pokemonProxyModel);

    ui->textBoxPokemonGeneratorSeed->setValues(InputType::Seed64Bit);
    ui->textBoxPokemonGeneratorIVAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonGeneratorInitialAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonGeneratorMaxAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonGeneratorOffset->setValues(InputType::Advance32Bit);

    ui->textBoxPokemonSearcherInitialIVAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonSearcherMaxIVAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonSearcherInitialAdvances->setValues(InputType::Advance32Bit);
    ui->textBoxPokemonSearcherMaxAdvances->setValues(InputType::Advance32Bit);

    ui->filterPokemonGenerator->disableControls(Controls::Ability | Controls::EncounterSlots | Controls::Gender | Controls::Height
                                                | Controls::Shiny | Controls::Weight);
    ui->filterPokemonSearcher->disableControls(Controls::Ability | Controls::DisableFilter | Controls::EncounterSlots | Controls::Gender
                                               | Controls::Height | Controls::Shiny | Controls::Weight);

    ui->comboBoxPokemonGeneratorLocation->enableAutoComplete();
    ui->comboBoxPokemonSearcherLocation->enableAutoComplete();

    ui->comboMenuPokemonGeneratorLead->addAction(tr("None"), toInt(Lead::None));
    ui->comboMenuPokemonGeneratorLead->addMenu(tr("Synchronize"), Translator::getNatures());

    ui->comboMenuPokemonSearcherLead->addAction(tr("None"), toInt(Lead::None));
    ui->comboMenuPokemonSearcherLead->addMenu(tr("Synchronize"), Translator::getNatures());

    auto *grottoAdvanceFinder = ui->tableViewGrottoGenerator->addAction(tr("Advance Finder"));
    ui->tableViewGrottoGenerator->setPrimaryAction(grottoAdvanceFinder);
    connect(grottoAdvanceFinder, &QAction::triggered, this, &HiddenGrotto::openGrottoAdvanceFinder);
    auto *removeGrottoTargetMark = ui->tableViewGrottoGenerator->addAction(tr("Remove target Mark"));
    ui->tableViewGrottoGenerator->setRemoveTargetAction(removeGrottoTargetMark);
    connect(removeGrottoTargetMark, &QAction::triggered, ui->tableViewGrottoGenerator, &TableView::clearTargetAdvance);
    auto *grottoGoToGenerator = ui->tableViewGrottoSearcher->addAction(tr("Go to Generator"));
    ui->tableViewGrottoSearcher->setSecondaryAction(grottoGoToGenerator);
    connect(grottoGoToGenerator, &QAction::triggered, this, &HiddenGrotto::grottoGoToGenerator);
    auto *grottoAdjacentSeeds = ui->tableViewGrottoSearcher->addAction(tr("Adjacent Seeds"));
    ui->tableViewGrottoSearcher->setPrimaryAction(grottoAdjacentSeeds);
    connect(grottoAdjacentSeeds, &QAction::triggered, this, &HiddenGrotto::openGrottoAdjacentSeeds);

    auto *pokemonAdvanceFinder = ui->tableViewPokemonGenerator->addAction(tr("Advance Finder"));
    ui->tableViewPokemonGenerator->setPrimaryAction(pokemonAdvanceFinder);
    connect(pokemonAdvanceFinder, &QAction::triggered, this, &HiddenGrotto::openPokemonAdvanceFinder);
    auto *removePokemonTargetMark = ui->tableViewPokemonGenerator->addAction(tr("Remove target Mark"));
    ui->tableViewPokemonGenerator->setRemoveTargetAction(removePokemonTargetMark);
    connect(removePokemonTargetMark, &QAction::triggered, ui->tableViewPokemonGenerator, &TableView::clearTargetAdvance);

    auto *adjacentSeeds = ui->tableViewPokemonSearcher->addAction(tr("Adjacent Seeds"));
    ui->tableViewPokemonSearcher->setPrimaryAction(adjacentSeeds);
    connect(adjacentSeeds, &QAction::triggered, this, &HiddenGrotto::openAdjacentSeeds);
    auto *pokemonGoToGenerator = ui->tableViewPokemonSearcher->addAction(tr("Go to Generator"));
    ui->tableViewPokemonSearcher->setSecondaryAction(pokemonGoToGenerator);
    connect(pokemonGoToGenerator, &QAction::triggered, this, &HiddenGrotto::pokemonGoToGenerator);

    connect(ui->profileDisplay, &ProfileDisplay5::profileChanged, this, &HiddenGrotto::profileChanged);
    connect(ui->profileDisplay, &ProfileDisplay5::profilesChanged, this, &HiddenGrotto::profilesChanged);
    connect(ui->tabGrottoRNGSelector, &TabWidget::transferFilters, this, &HiddenGrotto::transferFiltersGrotto);
    connect(ui->tabGrottoRNGSelector, &TabWidget::transferSettings, this, &HiddenGrotto::transferSettingsGrotto);
    connect(ui->tabPokemonRNGSelector, &TabWidget::transferFilters, this, &HiddenGrotto::transferFiltersPokemon);
    connect(ui->tabPokemonRNGSelector, &TabWidget::transferSettings, this, &HiddenGrotto::transferSettingsPokemon);
    connect(ui->comboBoxGrottoGeneratorLocation, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoGeneratorLocationIndexChanged);
    connect(ui->comboBoxGrottoSearcherLocation, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoSearcherLocationIndexChanged);
    connect(ui->comboBoxGrottoGeneratorPokemon, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoGeneratorUpdateFilter);
    connect(ui->comboBoxGrottoSearcherPokemon, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoSearcherUpdateFilter);
    connect(ui->comboBoxGrottoGeneratorItems, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoGeneratorUpdateFilter);
    auto updateGrottoSearcherTarget = [=] {
        bool itemTarget = ui->radioButtonGrottoSearcherItems->isChecked();
        ui->comboBoxGrottoSearcherPokemon->setEnabled(!itemTarget);
        ui->comboBoxGrottoSearcherItems->setEnabled(itemTarget);
        ui->spinBoxGrottoSearcherItemAmount->setEnabled(itemTarget);
        if (itemTarget)
        {
            ui->comboBoxGrottoSearcherPokemon->setCurrentIndex(0);
        }
        else
        {
            ui->comboBoxGrottoSearcherItems->setCurrentIndex(0);
            ui->spinBoxGrottoSearcherItemAmount->setValue(1);
        }
        grottoSearcherUpdateFilter();
    };
    connect(ui->radioButtonGrottoSearcherPokemon, &QRadioButton::toggled, this, updateGrottoSearcherTarget);
    connect(ui->radioButtonGrottoSearcherItems, &QRadioButton::toggled, this, updateGrottoSearcherTarget);
    connect(ui->comboBoxGrottoSearcherItems, &QComboBox::currentIndexChanged, this, &HiddenGrotto::grottoSearcherUpdateFilter);
    connect(ui->comboBoxGrottoSearcherItems, &QComboBox::currentIndexChanged, this, [=] {
        if (ui->comboBoxGrottoSearcherItems->getCurrentUShort() == 0)
        {
            ui->spinBoxGrottoSearcherItemAmount->setValue(1);
        }
    });
    connect(ui->comboBoxPokemonGeneratorLocation, &QComboBox::currentIndexChanged, this,
            &HiddenGrotto::pokemonGeneratorLocationIndexChanged);
    connect(ui->comboBoxPokemonSearcherLocation, &QComboBox::currentIndexChanged, this, &HiddenGrotto::pokemonSearcherLocationIndexChanged);
    connect(ui->comboBoxPokemonGeneratorPokemon, &QComboBox::currentIndexChanged, this, &HiddenGrotto::pokemonGeneratorPokemonIndexChanged);
    connect(ui->comboBoxPokemonSearcherPokemon, &QComboBox::currentIndexChanged, this, &HiddenGrotto::pokemonSearcherPokemonIndexChanged);
    connect(ui->pushButtonGrottoGenerate, &QPushButton::clicked, this, &HiddenGrotto::grottoGenerate);
    connect(ui->pushButtonGrottoSearch, &QPushButton::clicked, this, &HiddenGrotto::grottoSearch);
    connect(ui->pushButtonPokemonGenerate, &QPushButton::clicked, this, &HiddenGrotto::pokemonGenerate);
    connect(ui->pushButtonPokemonSearch, &QPushButton::clicked, this, &HiddenGrotto::pokemonSearch);
    connect(ui->filterPokemonGenerator, &Filter::showStatsChanged, pokemonGeneratorModel, &HiddenGrottoGeneratorModel5::setShowStats);
    connect(ui->filterPokemonSearcher, &Filter::showStatsChanged, pokemonSearcherModel, &HiddenGrottoSearcherModel5::setShowStats);
    connect(ui->filterPokemonSearcher, &Filter::ivsChanged, this, &HiddenGrotto::pokemonSearcherFastSearchChanged);
    connect(ui->textBoxPokemonSearcherInitialIVAdvances, &TextBox::textChanged, this, &HiddenGrotto::pokemonSearcherFastSearchChanged);
    connect(ui->textBoxPokemonSearcherMaxIVAdvances, &TextBox::textChanged, this, &HiddenGrotto::pokemonSearcherFastSearchChanged);

    std::vector<u16> locs;
    std::ranges::transform(encounter, std::back_inserter(locs), [](const HiddenGrottoArea &area) { return area.getLocation(); });
    auto locations = Translator::getLocations(locs, Game::BW2);

    ui->comboBoxGrottoGeneratorLocation->addItems(locations);
    ui->comboBoxGrottoSearcherLocation->addItems(locations);

    ui->comboBoxPokemonGeneratorLocation->addItems(locations);
    ui->comboBoxPokemonSearcherLocation->addItems(locations);

    updateProfiles();
    pokemonSearcherFastSearchChanged();
    ui->radioButtonGrottoSearcherPokemon->setChecked(true);
    ui->comboBoxGrottoSearcherItems->setEnabled(false);
    ui->spinBoxGrottoSearcherItemAmount->setEnabled(false);

    QSettings setting;
    setting.beginGroup(settingPrefix);
    if (setting.contains("geometry"))
    {
        this->restoreGeometry(setting.value("geometry").toByteArray());
    }
    if (setting.contains("startDateGrotto"))
    {
        ui->dateEditGrottoSearcherStartDate->setDate(setting.value("startDateGrotto").toDate());
    }
    if (setting.contains("endDateGrotto"))
    {
        ui->dateEditGrottoSearcherEndDate->setDate(setting.value("endDateGrotto").toDate());
    }
    if (setting.contains("startDatePokemon"))
    {
        ui->dateEditPokemonSearcherStartDate->setDate(setting.value("startDatePokemon").toDate());
    }
    if (setting.contains("endDatePokemon"))
    {
        ui->dateEditPokemonSearcherEndDate->setDate(setting.value("endDatePokemon").toDate());
    }
    setting.endGroup();
}

HiddenGrotto::~HiddenGrotto()
{
    QSettings setting;
    setting.beginGroup(settingPrefix);
    setting.setValue("geometry", this->saveGeometry());
    setting.setValue("startDateGrotto", ui->dateEditGrottoSearcherStartDate->date());
    setting.setValue("endDateGrotto", ui->dateEditGrottoSearcherEndDate->date());
    setting.setValue("startDatePokemon", ui->dateEditPokemonSearcherStartDate->date());
    setting.setValue("endDatePokemon", ui->dateEditPokemonSearcherEndDate->date());
    setting.endGroup();

    delete ivCache;
    delete shaCache;
    delete ui;
}

bool HiddenGrotto::hasProfiles() const
{
    return ui->profileDisplay->hasProfiles();
}

void HiddenGrotto::updateProfiles()
{
    ui->profileDisplay->updateProfiles();
}

bool HiddenGrotto::fastSearchEnabled() const
{
    if (ivCache == nullptr)
    {
        return false;
    }

    u32 initialAdvances = ui->textBoxPokemonSearcherInitialIVAdvances->getUInt();
    u32 maxAdvances = ui->textBoxPokemonSearcherMaxIVAdvances->getUInt();

    if (initialAdvances < ivCache->getInitialAdvances()
        || (initialAdvances + maxAdvances) > (ivCache->getInitialAdvances() + ivCache->getMaxAdvances()))
    {
        return false;
    }

    auto min = ui->filterPokemonSearcher->getMinIVs();
    auto max = ui->filterPokemonSearcher->getMaxIVs();

    return min[0] >= 30 && min[2] >= 30 && min[4] >= 30 && (min[1] >= 30 || min[3] >= 30) && (min[5] >= 30 || max[5] <= 1);
}

void HiddenGrotto::grottoGenerate()
{
    grottoGeneratorModel->clearModel();

    u64 seed = ui->textBoxGrottoGeneratorSeed->getULong();
    u32 initialAdvances = ui->textBoxGrottoGeneratorInitialAdvances->getUInt();
    u32 maxAdvances = ui->textBoxGrottoGeneratorMaxAdvances->getUInt();
    u32 offset = ui->textBoxGrottoGeneratorOffset->getUInt();
    auto grottoPower = ui->comboBoxGrottoGeneratorGrottoPower->getEnum<PassPower>();

    HiddenGrottoFilter filter(ui->checkListGrottoGeneratorSlot->getCheckedArray<11>(),
                              ui->checkListGrottoGeneratorGender->getCheckedArray<2>(),
                              ui->checkListGrottoGeneratorGroup->getCheckedArray<4>());
    HiddenGrottoSlotGenerator generator(initialAdvances, maxAdvances, offset, grottoPower,
                                        encounter[ui->comboBoxGrottoGeneratorLocation->currentIndex()], *currentProfile, filter);

    auto states = generator.generate(seed);
    if (hasUnchecked(ui->checkListGrottoGeneratorSlot->getCheckedArray<11>())
        || hasUnchecked(ui->checkListGrottoGeneratorGender->getCheckedArray<2>())
        || hasUnchecked(ui->checkListGrottoGeneratorGroup->getCheckedArray<4>()))
    {
        std::erase_if(states, [](const auto &state) { return !state.isValid(); });
    }
    grottoGeneratorModel->addItems(states);
}

void HiddenGrotto::openGrottoAdjacentSeeds()
{
    const QModelIndex index = grottoProxyModel->mapToSource(ui->tableViewGrottoSearcher->currentIndex());
    if (!currentProfile || !index.isValid()) return;

    const auto &result = grottoSearcherModel->getItem(index.row());
    auto *window = new AdjacentSeeds(AdjacentSeedType::Other, result.getButtons(), result.getDateTime(), *currentProfile);
    emit adjacentSeedsOpened(window);
    window->show();
}

void HiddenGrotto::highlightSeedInSpawnGenerator(const Profile5 &profile, u64 seed, u32 first, u32 last)
{
    if (!ResultToGenerator5::selectHighlightProfile(ui->profileDisplay, profile))
    {
        return;
    }

    if (currentProfile && ResultToGenerator5::prepareSeedHighlight(
                              seed, first, last, *currentProfile, ui->textBoxGrottoGeneratorSeed, ui->textBoxGrottoGeneratorInitialAdvances,
                              ui->textBoxGrottoGeneratorMaxAdvances, ui->tableViewGrottoGenerator))
    {
        ui->tabWidget->setCurrentWidget(ui->tabGrotto);
        ui->tabGrottoRNGSelector->setCurrentIndex(0);
        grottoGenerate();
        ResultToGenerator5::scrollToFirstMarkedAdvance(ui->tableViewGrottoGenerator);
        raise();
        activateWindow();
    }
}

void HiddenGrotto::grottoGoToGenerator()
{
    if (!ui->tableViewGrottoSearcher->currentIndex().isValid()) return;
    QModelIndex index = grottoProxyModel->mapToSource(ui->tableViewGrottoSearcher->currentIndex());
    const auto &result = grottoSearcherModel->getItem(index.row());
    const auto &state = result.getState();
    ui->comboBoxGrottoGeneratorLocation->setCurrentIndex(ui->comboBoxGrottoSearcherLocation->currentIndex());
    ui->tabGrottoRNGSelector->setCurrentIndex(0);
    ui->textBoxGrottoGeneratorSeed->setText(QString::number(result.getInitialSeed(), 16).toUpper());
    ui->textBoxGrottoGeneratorMaxAdvances->setText(
        QString::number(ResultToGenerator5::getMaxAdvances(result.getInitialSeed(), state.getAdvances(), 10, *currentProfile)));
    int power = ui->comboBoxGrottoGeneratorGrottoPower->findData(toInt(state.getPassPower()));
    if (power >= 0) ui->comboBoxGrottoGeneratorGrottoPower->setCurrentIndex(power);
    ui->tableViewGrottoGenerator->setTargetAdvance(state.getAdvances());
    grottoGenerate();
    ResultToGenerator5::scrollToFirstMarkedAdvance(ui->tableViewGrottoGenerator);
}

void HiddenGrotto::grottoGeneratorLocationIndexChanged(int index)
{
    if (index >= 0)
    {
        auto &area = encounter[ui->comboBoxGrottoGeneratorLocation->currentIndex()];
        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        auto pokemon = area.getUniqueSpecies(version);
        auto pokemonNames = area.getSpecieNames(version);

        ui->comboBoxGrottoGeneratorPokemon->clear();
        ui->comboBoxGrottoGeneratorPokemon->addItem("-");
        for (int i = 0; i < pokemon.size(); i++)
        {
            ui->comboBoxGrottoGeneratorPokemon->addItem(QString::fromStdString(pokemonNames[i]), pokemon[i]);
        }

        auto item = area.getUniqueItems();
        auto itemNames = area.getItemNames();

        ui->comboBoxGrottoGeneratorItems->clear();
        ui->comboBoxGrottoGeneratorItems->addItem("-");
        for (int i = 0; i < item.size(); i++)
        {
            ui->comboBoxGrottoGeneratorItems->addItem(QString::fromStdString(itemNames[i]), item[i]);
        }
    }
}

void HiddenGrotto::grottoGeneratorUpdateFilter()
{
    std::vector<bool> groups(4, false);
    std::vector<bool> encounterSlots(11, false);

    const auto &area = encounter[ui->comboBoxGrottoGeneratorLocation->currentIndex()];
    Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
    u16 specie = ui->comboBoxGrottoGeneratorPokemon->getCurrentUShort();
    u16 item = ui->comboBoxGrottoGeneratorItems->getCurrentUShort();

    for (u8 group = 0; group < 4; group++)
    {
        u8 slot = 0;
        for (; slot < 3; slot++)
        {
            if (specie != 0 && specie == area.getPokemon(group, slot, version).getSpecie())
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }

        for (; slot < 7; slot++)
        {
            if (item != 0 && item == area.getItem(group, slot - 3))
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }

        for (; slot < 11; slot++)
        {
            if (item != 0 && item == area.getHiddenItem(group, slot - 7))
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }

        ui->checkListGrottoGeneratorGroup->setChecks(groups);
        ui->checkListGrottoGeneratorSlot->setChecks(encounterSlots);
    }
}

void HiddenGrotto::grottoSearch()
{
    Date start = ui->dateEditGrottoSearcherStartDate->getDate();
    Date end = ui->dateEditGrottoSearcherEndDate->getDate();
    if (start > end)
    {
        QMessageBox msg(QMessageBox::Warning, tr("Invalid date range"), tr("Start date is after end date"));
        msg.exec();
        return;
    }

    grottoSearcherModel->clearModel();
    ui->pushButtonGrottoSearch->setEnabled(false);
    ui->pushButtonGrottoCancel->setEnabled(true);

    u32 initialAdvances = ui->textBoxGrottoSearcherInitialAdvances->getUInt();
    u32 maxAdvances = ui->textBoxGrottoSearcherMaxAdvances->getUInt();
    auto grottoPowers = getCheckedPassPowers(ui->comboBoxGrottoSearcherGrottoPower);
    bool showPassPower = hasGrottoPower(grottoPowers);
    grottoSearcherModel->setShowPassPower(showPassPower);
    bool itemTarget = ui->radioButtonGrottoSearcherItems->isChecked();
    u16 item = itemTarget ? ui->comboBoxGrottoSearcherItems->getCurrentUShort() : 0;
    u8 itemAmount = itemTarget ? static_cast<u8>(ui->spinBoxGrottoSearcherItemAmount->value()) : 1;

    HiddenGrottoFilter filter(ui->checkListGrottoSearcherSlot->getCheckedArray<11>(),
                              ui->checkListGrottoSearcherGender->getCheckedArray<2>(),
                              ui->checkListGrottoSearcherGroup->getCheckedArray<4>());
    HiddenGrottoSlotGenerator generator(initialAdvances, maxAdvances, 0, grottoPowers,
                                        encounter[ui->comboBoxGrottoSearcherLocation->currentIndex()], *currentProfile, filter, item,
                                        itemAmount);
    auto *searcher = new Searcher5<HiddenGrottoSlotGenerator, HiddenGrottoState>(generator, *currentProfile);

    int maxProgress = Keypresses::getKeypresses(*currentProfile).size();
    maxProgress *= start.daysTo(end) + 1;
    maxProgress *= currentProfile->getTimer0Max() - currentProfile->getTimer0Min() + 1;
    searcher->setMaxProgress(maxProgress);

    QSettings settings;
    int threads = settings.value("settings/threads").toInt();

    auto *timer = new QTimer(this);
    connect(ui->pushButtonGrottoCancel, &QPushButton::clicked, timer, [this, searcher] {
        searcher->cancelSearch();
        ui->pushButtonGrottoCancel->setEnabled(false);
    });
    connect(timer, &QTimer::timeout, this, [this, searcher, timer, showPassPower] {
        auto results = searcher->getResults();
        std::erase_if(results, [](const auto &result) { return !result.getState().isValid(); });
        grottoSearcherModel->addItems(results);
        if (showPassPower)
        {
            ui->tableViewGrottoSearcher->resizeColumnToContents(1);
        }
        ui->progressBarGrotto->setValue(searcher->getProgress());

        if (!searcher->isSearching())
        {
            timer->stop();

            auto results = searcher->getResults();
            std::erase_if(results, [](const auto &result) { return !result.getState().isValid(); });
            grottoSearcherModel->addItems(results);
            if (showPassPower)
            {
                ui->tableViewGrottoSearcher->resizeColumnToContents(1);
            }
            ui->progressBarGrotto->setValue(searcher->getProgress());

            ui->pushButtonGrottoSearch->setEnabled(true);
            ui->pushButtonGrottoCancel->setEnabled(false);

            delete searcher;
            timer->deleteLater();
        }
    });

    searcher->startSearch(threads, start, end);
    timer->start(1000);
}

void HiddenGrotto::grottoSearcherLocationIndexChanged(int index)
{
    if (index >= 0)
    {
        const auto &area = encounter[ui->comboBoxGrottoSearcherLocation->currentIndex()];

        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        std::vector<u16> pokemon = area.getUniqueSpecies(version);
        std::vector<std::string> pokemonNames = area.getSpecieNames(version);

        ui->comboBoxGrottoSearcherPokemon->clear();
        ui->comboBoxGrottoSearcherPokemon->addItem("-");
        for (int i = 0; i < pokemon.size(); i++)
        {
            ui->comboBoxGrottoSearcherPokemon->addItem(QString::fromStdString(pokemonNames[i]), pokemon[i]);
        }

        std::vector<u16> item = area.getUniqueItems();
        std::vector<std::string> itemNames = area.getItemNames();

        ui->comboBoxGrottoSearcherItems->clear();
        ui->comboBoxGrottoSearcherItems->addItem("-");
        for (int i = 0; i < item.size(); i++)
        {
            ui->comboBoxGrottoSearcherItems->addItem(QString::fromStdString(itemNames[i]), item[i]);
        }

        ui->spinBoxGrottoSearcherItemAmount->setValue(1);
    }
}

void HiddenGrotto::grottoSearcherUpdateFilter()
{
    std::vector<bool> groups(4, false);
    std::vector<bool> encounterSlots(11, false);

    const auto &area = encounter[ui->comboBoxGrottoSearcherLocation->currentIndex()];
    Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
    bool itemTarget = ui->radioButtonGrottoSearcherItems->isChecked();
    u16 specie = itemTarget ? 0 : ui->comboBoxGrottoSearcherPokemon->getCurrentUShort();
    u16 item = itemTarget ? ui->comboBoxGrottoSearcherItems->getCurrentUShort() : 0;

    for (u8 group = 0; group < 4; group++)
    {
        u8 slot = 0;
        for (; slot < 3; slot++)
        {
            if (specie != 0 && specie == area.getPokemon(group, slot, version).getSpecie())
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }

        for (; slot < 7; slot++)
        {
            if (item != 0 && item == area.getItem(group, slot - 3))
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }

        for (; slot < 11; slot++)
        {
            if (item != 0 && item == area.getHiddenItem(group, slot - 7))
            {
                groups[group] = true;
                encounterSlots[slot] = true;
            }
        }
    }

    ui->checkListGrottoSearcherGroup->setChecks(groups);
    ui->checkListGrottoSearcherSlot->setChecks(encounterSlots);
}

void HiddenGrotto::openAdjacentSeeds()
{
    QModelIndex index = pokemonProxyModel->mapToSource(ui->tableViewPokemonSearcher->currentIndex());
    const auto &state = pokemonSearcherModel->getItem(index.row());

    auto *window = new AdjacentSeeds(AdjacentSeedType::Normal, state.getButtons(), state.getDateTime(), *currentProfile);
    emit adjacentSeedsOpened(window);
    window->show();
}

void HiddenGrotto::highlightSeedInGenerator(const Profile5 &profile, u64 seed, u32 first, u32 last)
{
    if (!ResultToGenerator5::selectHighlightProfile(ui->profileDisplay, profile))
    {
        return;
    }

    if (currentProfile && ResultToGenerator5::prepareSeedHighlight(
                              seed, first, last, *currentProfile, ui->textBoxPokemonGeneratorSeed, ui->textBoxPokemonGeneratorInitialAdvances,
                              ui->textBoxPokemonGeneratorMaxAdvances, ui->tableViewPokemonGenerator))
    {
        ui->tabWidget->setCurrentWidget(ui->tabPokemon);
        ui->tabPokemonRNGSelector->setCurrentIndex(0);
        pokemonGenerate();
        ResultToGenerator5::scrollToFirstMarkedAdvance(ui->tableViewPokemonGenerator);
        raise();
        activateWindow();
    }
}

void HiddenGrotto::openGrottoAdvanceFinder()
{
    auto *grottoAdvanceFinder = new AdvanceFinder(grottoGeneratorModel, ui->tableViewGrottoGenerator, currentProfile, this);
    grottoAdvanceFinder->show();
}

void HiddenGrotto::openPokemonAdvanceFinder()
{
    auto *pokemonAdvanceFinder = new AdvanceFinder(pokemonGeneratorModel, ui->tableViewPokemonGenerator, currentProfile, this);
    pokemonAdvanceFinder->show();
}

void HiddenGrotto::pokemonGoToGenerator()
{
    if (!ui->tableViewPokemonSearcher->currentIndex().isValid()) return;
    QModelIndex index = pokemonProxyModel->mapToSource(ui->tableViewPokemonSearcher->currentIndex());
    const auto &result = pokemonSearcherModel->getItem(index.row());
    const auto &state = result.getState();
    transferSettingsPokemon(1);
    ui->tabPokemonRNGSelector->setCurrentIndex(0);
    ui->textBoxPokemonGeneratorSeed->setText(QString::number(result.getInitialSeed(), 16).toUpper());
    ui->textBoxPokemonGeneratorIVAdvances->setText(QString::number(state.getIVAdvances()));
    ui->textBoxPokemonGeneratorMaxAdvances->setText(
        QString::number(ResultToGenerator5::getMaxAdvances(result.getInitialSeed(), state.getAdvances(), 10, *currentProfile)));
    ResultToGenerator5::setPreferredLead(ui->comboMenuPokemonGeneratorLead, state.getLeadMask(), state.getNature());
    ui->tableViewPokemonGenerator->setTargetAdvance(state.getAdvances());
    pokemonGenerate();
    ResultToGenerator5::scrollToFirstMarkedAdvance(ui->tableViewPokemonGenerator);
}

void HiddenGrotto::pokemonGenerate()
{
    if (!ui->filterPokemonGenerator->isValid(ui->spinBoxPokemonGeneratorLevelMin->value(), ui->spinBoxPokemonGeneratorLevelMax->value()))
    {
        return;
    }

    pokemonGeneratorModel->clearModel();

    u64 seed = ui->textBoxPokemonGeneratorSeed->getULong();
    u32 ivAdvances = ui->textBoxPokemonGeneratorIVAdvances->getUInt();
    u32 initialAdvances = ui->textBoxPokemonGeneratorInitialAdvances->getUInt();
    u32 maxAdvances = ui->textBoxPokemonGeneratorMaxAdvances->getUInt();
    u32 offset = ui->textBoxPokemonGeneratorOffset->getUInt();
    auto lead = ui->comboMenuPokemonGeneratorLead->getEnum<Lead>();
    u8 gender = ui->comboBoxPokemonGeneratorGender->getCurrentUChar();

    const auto &area = encounter[ui->comboBoxPokemonGeneratorLocation->currentIndex()];
    auto slot = getPokemonSlot(area, ui->comboBoxPokemonGeneratorPokemon->getCurrentUChar(), currentProfile->getVersion());

    auto filter = ui->filterPokemonGenerator->getFilter<StateFilter>();
    HiddenGrottoGenerator generator(initialAdvances, maxAdvances, offset, lead, gender, slot, *currentProfile, filter);

    auto states = generator.generate(seed, ivAdvances, 0);
    pokemonGeneratorModel->addItems(states);
}

void HiddenGrotto::pokemonGeneratorLocationIndexChanged(int index)
{
    if (index >= 0)
    {
        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        updatePokemonList(ui->comboBoxPokemonGeneratorPokemon, encounter[ui->comboBoxPokemonGeneratorLocation->currentIndex()], version);
    }
}

void HiddenGrotto::pokemonGeneratorPokemonIndexChanged(int index)
{
    if (index >= 0)
    {
        const auto &area = encounter[ui->comboBoxPokemonGeneratorLocation->currentIndex()];
        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        auto pokemon = getPokemonSlot(area, ui->comboBoxPokemonGeneratorPokemon->getCurrentUChar(), version);

        ui->comboBoxPokemonGeneratorGender->clear();
        switch (pokemon.getInfo()->getGender())
        {
        case 0: // Male Only
            ui->comboBoxPokemonGeneratorGender->addItem(QString::fromStdString(Translator::getGender(0)), 0);
            break;
        case 254: // Female Only
            ui->comboBoxPokemonGeneratorGender->addItem(QString::fromStdString(Translator::getGender(1)), 1);
            break;
        case 255: // Genderless
            ui->comboBoxPokemonGeneratorGender->addItem(QString::fromStdString(Translator::getGender(2)), 2);
            break;
        default:
            ui->comboBoxPokemonGeneratorGender->addItem(QString::fromStdString(Translator::getGender(0)), 0);
            ui->comboBoxPokemonGeneratorGender->addItem(QString::fromStdString(Translator::getGender(1)), 1);
            break;
        }

        ui->spinBoxPokemonGeneratorLevelMin->setValue(pokemon.getMinLevel());
        ui->spinBoxPokemonGeneratorLevelMax->setValue(pokemon.getMaxLevel());
        ui->filterPokemonGenerator->setLevelRange(pokemon.getMinLevel(), pokemon.getMaxLevel());
    }
}

void HiddenGrotto::pokemonSearch()
{
    Date start = ui->dateEditPokemonSearcherStartDate->getDate();
    Date end = ui->dateEditPokemonSearcherEndDate->getDate();
    if (start > end)
    {
        QMessageBox msg(QMessageBox::Warning, tr("Invalid date range"), tr("Start date is after end date"));
        msg.exec();
        return;
    }

    if (!ui->filterPokemonSearcher->isValid(ui->spinBoxPokemonSearcherLevelMin->value(), ui->spinBoxPokemonSearcherLevelMax->value()))
    {
        return;
    }

    pokemonSearcherModel->clearModel();

    ui->pushButtonPokemonSearch->setEnabled(false);
    ui->pushButtonPokemonCancel->setEnabled(true);

    u32 initialIVAdvances = ui->textBoxPokemonSearcherInitialIVAdvances->getUInt();
    u32 maxIVAdvances = ui->textBoxPokemonSearcherMaxIVAdvances->getUInt();
    u32 initialAdvances = ui->textBoxPokemonSearcherInitialAdvances->getUInt();
    u32 maxAdvances = ui->textBoxPokemonSearcherMaxAdvances->getUInt();
    auto lead = ui->comboMenuPokemonSearcherLead->getEnum<Lead>();
    u8 gender = ui->comboBoxPokemonSearcherGender->getCurrentUChar();

    const auto &area = encounter[ui->comboBoxPokemonSearcherLocation->currentIndex()];
    auto slot = getPokemonSlot(area, ui->comboBoxPokemonSearcherPokemon->getCurrentUChar(), currentProfile->getVersion());

    auto filter = ui->filterPokemonSearcher->getFilter<StateFilter>();
    HiddenGrottoGenerator generator(initialAdvances, maxAdvances, 0, lead, gender, slot, *currentProfile, filter);

    SearcherBase5<HiddenGrottoGenerator, State5> *searcher;
    if (fastSearchEnabled())
    {
        auto ivMap = ivCache->getCache(initialIVAdvances, maxIVAdvances, currentProfile->getVersion(), CacheType::Normal, filter);
        if (shaCache && shaCache->isValid(*currentProfile))
        {
            auto shaMap = shaCache->getCache(initialIVAdvances, maxIVAdvances, start, end, ivMap, CacheType::Normal, *currentProfile);
            searcher = new HiddenGrottoIVSearcherCacheFast(initialIVAdvances, maxIVAdvances, shaMap, ivMap, generator, *currentProfile);
        }
        else
        {
            searcher = new HiddenGrottoIVSearcherFast(initialIVAdvances, maxIVAdvances, ivMap, generator, *currentProfile);
        }
    }
    else
    {
        searcher = new HiddenGrottoIVSearcher(initialIVAdvances, maxIVAdvances, generator, *currentProfile);
    }

    searcher->setMaxProgress(searcher->getMaxProgress(start, end));

    QSettings settings;
    int threads = settings.value("settings/threads").toInt();

    auto *timer = new QTimer(this);
    connect(ui->pushButtonPokemonCancel, &QPushButton::clicked, timer, [this, searcher] {
        searcher->cancelSearch();
        ui->pushButtonPokemonCancel->setEnabled(false);
    });
    connect(timer, &QTimer::timeout, this, [this, searcher, timer] {
        pokemonSearcherModel->addItems(searcher->getResults());
        ui->progressBarPokemon->setValue(searcher->getProgress());

        if (!searcher->isSearching())
        {
            timer->stop();

            pokemonSearcherModel->addItems(searcher->getResults());
            ui->progressBarPokemon->setValue(searcher->getProgress());

            ui->pushButtonPokemonSearch->setEnabled(true);
            ui->pushButtonPokemonCancel->setEnabled(false);

            delete searcher;
            timer->deleteLater();
        }
    });

    searcher->startSearch(threads, start, end);
    timer->start(1000);
}

void HiddenGrotto::pokemonSearcherFastSearchChanged()
{
    if (fastSearchEnabled())
    {
        if (shaCache && shaCache->isValid(*currentProfile))
        {
            ui->labelPokemonSearcherIVFastSearch->setText(tr("Settings are configured for fast IV/SHA searching"));
        }
        else
        {
            ui->labelPokemonSearcherIVFastSearch->setText(
                tr("Settings are configured for fast IV searching.\nProfile is missing or has an incompatible SHA cache."));
        }
    }
    else
    {
        if (ivCache == nullptr)
        {
            ui->labelPokemonSearcherIVFastSearch->setText(tr("Profile does not have a IV cache file configured"));
        }
        else
        {
            QStringList text
                = { tr("Settings are not configured for fast searching"),
                    tr("Keep initial/max advances below %1/%2").arg(ivCache->getInitialAdvances()).arg(ivCache->getMaxAdvances()),
                    tr("Ensure IV filters are set to common spreads") };
            ui->labelPokemonSearcherIVFastSearch->setText(text.join('\n'));
        }
    }
}

void HiddenGrotto::pokemonSearcherLocationIndexChanged(int index)
{
    if (index >= 0)
    {
        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        updatePokemonList(ui->comboBoxPokemonSearcherPokemon, encounter[ui->comboBoxPokemonSearcherLocation->currentIndex()], version);
    }
}

void HiddenGrotto::pokemonSearcherPokemonIndexChanged(int index)
{
    if (index >= 0)
    {
        const auto &area = encounter[ui->comboBoxPokemonSearcherLocation->currentIndex()];
        Game version = currentProfile != nullptr ? currentProfile->getVersion() : Game::White2;
        auto pokemon = getPokemonSlot(area, ui->comboBoxPokemonSearcherPokemon->getCurrentUChar(), version);

        ui->comboBoxPokemonSearcherGender->clear();
        switch (pokemon.getInfo()->getGender())
        {
        case 0: // Male Only
            ui->comboBoxPokemonSearcherGender->addItem(QString::fromStdString(Translator::getGender(0)), 0);
            break;
        case 254: // Female Only
            ui->comboBoxPokemonSearcherGender->addItem(QString::fromStdString(Translator::getGender(1)), 1);
            break;
        case 255: // Genderless
            ui->comboBoxPokemonSearcherGender->addItem(QString::fromStdString(Translator::getGender(2)), 2);
            break;
        default:
            ui->comboBoxPokemonSearcherGender->addItem(QString::fromStdString(Translator::getGender(0)), 0);
            ui->comboBoxPokemonSearcherGender->addItem(QString::fromStdString(Translator::getGender(1)), 1);
            break;
        }

        ui->spinBoxPokemonSearcherLevelMin->setValue(pokemon.getMinLevel());
        ui->spinBoxPokemonSearcherLevelMax->setValue(pokemon.getMaxLevel());
        ui->filterPokemonSearcher->setLevelRange(pokemon.getMinLevel(), pokemon.getMaxLevel());
    }
}

void HiddenGrotto::profileChanged(const Profile5 &profile)
{
    currentProfile = &profile;

    if (ivCache)
    {
        delete ivCache;
        ivCache = nullptr;
    }

    if (shaCache)
    {
        delete shaCache;
        shaCache = nullptr;
    }

    auto ivCachePath = currentProfile->getIVCache();
    if (!ivCachePath.empty())
    {
        ivCache = new IVCache(ivCachePath);
    }

    auto shaCachePath = currentProfile->getSHACache();
    if (!shaCachePath.empty())
    {
        shaCache = new SHA1Cache(shaCachePath);
        ui->dateEditPokemonSearcherStartDate->setDateRange(shaCache->getStartDate(), shaCache->getEndDate());
        ui->dateEditPokemonSearcherEndDate->setDateRange(shaCache->getStartDate(), shaCache->getEndDate());
    }
    else
    {
        ui->dateEditPokemonSearcherStartDate->clearDateRange();
        ui->dateEditPokemonSearcherEndDate->clearDateRange();
    }

    grottoGeneratorLocationIndexChanged(ui->comboBoxGrottoGeneratorLocation->currentIndex());
    grottoSearcherLocationIndexChanged(ui->comboBoxGrottoSearcherLocation->currentIndex());
    pokemonGeneratorLocationIndexChanged(ui->comboBoxPokemonGeneratorLocation->currentIndex());
    pokemonSearcherLocationIndexChanged(ui->comboBoxPokemonSearcherLocation->currentIndex());
    pokemonSearcherFastSearchChanged();
}

void HiddenGrotto::transferFiltersGrotto(int index)
{
    if (index == 0)
    {
        ui->checkListGrottoSearcherSlot->setChecks(ui->checkListGrottoGeneratorSlot->getChecked());
        ui->checkListGrottoSearcherGroup->setChecks(ui->checkListGrottoGeneratorGroup->getChecked());
        ui->checkListGrottoSearcherGender->setChecks(ui->checkListGrottoGeneratorGender->getChecked());
    }
    else
    {
        ui->checkListGrottoGeneratorSlot->setChecks(ui->checkListGrottoSearcherSlot->getChecked());
        ui->checkListGrottoGeneratorGroup->setChecks(ui->checkListGrottoSearcherGroup->getChecked());
        ui->checkListGrottoGeneratorGender->setChecks(ui->checkListGrottoSearcherGender->getChecked());
    }
}

void HiddenGrotto::transferSettingsGrotto(int index)
{
    if (index == 0)
    {
        ui->comboBoxGrottoSearcherLocation->setCurrentIndex(ui->comboBoxGrottoGeneratorLocation->currentIndex());
        if (ui->comboBoxGrottoGeneratorItems->currentIndex() != 0)
        {
            ui->radioButtonGrottoSearcherItems->setChecked(true);
            ui->comboBoxGrottoSearcherPokemon->setCurrentIndex(0);
            ui->comboBoxGrottoSearcherItems->setCurrentIndex(ui->comboBoxGrottoGeneratorItems->currentIndex());
        }
        else
        {
            ui->radioButtonGrottoSearcherPokemon->setChecked(true);
            ui->comboBoxGrottoSearcherItems->setCurrentIndex(0);
            ui->spinBoxGrottoSearcherItemAmount->setValue(1);
            ui->comboBoxGrottoSearcherPokemon->setCurrentIndex(ui->comboBoxGrottoGeneratorPokemon->currentIndex());
        }
    }
    else
    {
        ui->comboBoxGrottoGeneratorLocation->setCurrentIndex(ui->comboBoxGrottoSearcherLocation->currentIndex());
        ui->comboBoxGrottoGeneratorPokemon->setCurrentIndex(ui->comboBoxGrottoSearcherPokemon->currentIndex());
        ui->comboBoxGrottoGeneratorItems->setCurrentIndex(ui->comboBoxGrottoSearcherItems->currentIndex());
    }
}

void HiddenGrotto::transferFiltersPokemon(int index)
{
    if (index == 0)
    {
        ui->filterPokemonSearcher->copyFrom(ui->filterPokemonGenerator);
    }
    else
    {
        ui->filterPokemonGenerator->copyFrom(ui->filterPokemonSearcher);
    }
}

void HiddenGrotto::transferSettingsPokemon(int index)
{
    if (index == 0)
    {
        ui->comboBoxPokemonSearcherLocation->setCurrentIndex(ui->comboBoxPokemonGeneratorLocation->currentIndex());
        ui->comboBoxPokemonSearcherPokemon->setCurrentIndex(ui->comboBoxPokemonGeneratorPokemon->currentIndex());
        ui->comboBoxPokemonSearcherGender->setCurrentIndex(ui->comboBoxPokemonGeneratorGender->currentIndex());
    }
    else
    {
        ui->comboBoxPokemonGeneratorLocation->setCurrentIndex(ui->comboBoxPokemonSearcherLocation->currentIndex());
        ui->comboBoxPokemonGeneratorPokemon->setCurrentIndex(ui->comboBoxPokemonSearcherPokemon->currentIndex());
        ui->comboBoxPokemonGeneratorGender->setCurrentIndex(ui->comboBoxPokemonSearcherGender->currentIndex());
    }
}
