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

#include "PokeRadarModel.hpp"

#include <Core/Util/Translator.hpp>
#include <Core/Util/Utilities.hpp>
#include <Model/Util/LeadDisplay.hpp>
#include <QStringList>
#include <algorithm>
#include <iterator>
#include <map>

PokeRadarModel4::PokeRadarModel4(QObject *parent, bool searcher) :
    TableModel(parent),
    searcher(searcher),
    showSearcherBattleAdvances(false),
    showStats(false)
{
}

int PokeRadarModel4::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : searcher ? 27 : 30;
}

QVariant PokeRadarModel4::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
    {
        return QVariant();
    }

    const PokeRadarState &state = model[index.row()];
    int column = index.column();
    if (role == Qt::ToolTipRole && searcher && column == targetPatchColumn)
    {
        return getTargetPatchesTooltip(state);
    }
    if (role != Qt::DisplayRole)
    {
        return QVariant();
    }
    if (searcher)
    {
        if (column < 10)
        {
            switch (column)
            {
            case 0:
                return state.hasSearcherPokemon()
                    ? QString::number(state.getSearcherPokemon().getSeed(), 16).toUpper().rightJustified(8, '0')
                    : QStringLiteral("-");
            case 1:
                return state.hasSearcherPokemon() ? QVariant(state.getSearcherPokemon().getSeed() & 0xffff) : QVariant(QStringLiteral("-"));
            case 2:
                return state.hasSearcherPokemon() ? QVariant((state.getSearcherPokemon().getSeed() >> 16) & 0xff) : QVariant(QStringLiteral("-"));
            case 3:
                return state.hasSearcherPokemon() ? LeadDisplay::getLeadName(state.getSearcherPokemon().getLeadMask(), true, true)
                                                  : QStringLiteral("-");
            case 4:
                return state.getAdvances();
            case patchLeadColumn:
                return state.getPatchLeadMask() != 0 ? LeadDisplay::getLeadName(state.getPatchLeadMask(), true, true) : QStringLiteral("-");
            case targetPatchColumn:
                return getTargetPatches(state);
            case 7:
                return state.getChain();
            case 8:
                return getSkip(state);
            case 9:
                return getResults(state);
            }
        }

        return getPokemonData(state, column - 10);
    }

    column = mapGeneratorColumn(column);
    if ((column == 1 || column == 2 || column > 12) && !state.hasPokemon())
    {
        return QStringLiteral("-");
    }

    switch (column)
    {
    case 0:
        return state.getAdvances();
    case 1:
        return state.getDisplayedPatchAdvances();
    case 2:
        return state.getDisplayedBattleAdvances();
    case 3:
        return QString::fromStdString(Utilities4::getChatot(state.getChatot()));
    case 4:
        return getSkip(state);
    case 5:
        return getCoordinates(state, 0);
    case 6:
        return getCoordinates(state, 1);
    case 7:
        return getCoordinates(state, 2);
    case 8:
        return getCoordinates(state, 3);
    case 9:
        return getCoordinates(state.getBattlePatches(), state.getBattlePatchesVisible(), 0);
    case 10:
        return getCoordinates(state.getBattlePatches(), state.getBattlePatchesVisible(), 1);
    case 11:
        return getCoordinates(state.getBattlePatches(), state.getBattlePatchesVisible(), 2);
    case 12:
        return getCoordinates(state.getBattlePatches(), state.getBattlePatchesVisible(), 3);
    case 13:
    case 14:
    case 15:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
        return getPokemonData(state, column - 13);
    }

    return QVariant();
}

QVariant PokeRadarModel4::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
    {
        if (searcher)
        {
            switch (section)
            {
            case 0:
                return tr("Seed");
            case 1:
                return tr("Delay");
            case 2:
                return tr("Hour");
            case 3:
                return tr("Lead");
            case 4:
                return tr("Target Advance");
            case patchLeadColumn:
                return tr("Patch Lead");
            case targetPatchColumn:
                return tr("Target Patch");
            case 7:
                return tr("Chain");
            case 8:
                return tr("Skip");
            case 9:
                return tr("Activation");
            default:
                return getPokemonHeader(section - 10);
            }
        }

        section = mapGeneratorColumn(section);
        switch (section)
        {
        case 0:
            return tr("Advances");
        case 1:
            return tr("Patch Adv");
        case 2:
            return tr("Battle Adv");
        case 3:
            return tr("Chatot");
        case 4:
            return tr("Skip");
        case 5:
            return tr("Weak");
        case 6:
            return tr("Strong");
        case 7:
            return tr("Continue");
        case 8:
            return tr("Shiny");
        case 9:
            return tr("Battle Weak");
        case 10:
            return tr("Battle Strong");
        case 11:
            return tr("Battle Cont");
        case 12:
            return tr("Battle Shiny");
        case 13:
            return tr("Item");
        case 14:
            return tr("Slot");
        case 15:
            return tr("Level");
        case 16:
            return tr("PID");
        case 17:
            return tr("Shiny");
        case 18:
            return tr("Nature");
        case 19:
            return tr("Ability");
        case 20:
            return tr("HP");
        case 21:
            return tr("Atk");
        case 22:
            return tr("Def");
        case 23:
            return tr("SpA");
        case 24:
            return tr("SpD");
        case 25:
            return tr("Spe");
        case 26:
            return tr("Hidden");
        case 27:
            return tr("Power");
        case 28:
            return tr("Gender");
        case 29:
            return tr("Characteristic");
        }
    }

    return QVariant();
}

QVariant PokeRadarModel4::getPokemonData(const PokeRadarState &state, int column) const
{
    bool isSearcherState = searcher && state.hasSearcherPokemon();
    if (!state.hasPokemon())
    {
        return QStringLiteral("-");
    }

    switch (column)
    {
    case 0:
        return QString::fromStdString(Translator::getItem(isSearcherState ? state.getSearcherPokemon().getItem() : state.getPokemon().getItem()));
    case 1:
        return QString("%1: %2")
            .arg(isSearcherState ? state.getSearcherPokemon().getEncounterSlot() : state.getPokemon().getEncounterSlot())
            .arg(QString::fromStdString(Translator::getSpecie(isSearcherState ? state.getSearcherPokemon().getSpecie() : state.getPokemon().getSpecie(),
                                                              isSearcherState ? state.getSearcherPokemon().getForm() : state.getPokemon().getForm())));
    case 2:
        return isSearcherState ? state.getSearcherPokemon().getLevel() : state.getPokemon().getLevel();
    case 3:
        return QString::number(isSearcherState ? state.getSearcherPokemon().getPID() : state.getPokemon().getPID(), 16).toUpper().rightJustified(8, '0');
    case 4:
    {
        u8 shiny = isSearcherState ? state.getSearcherPokemon().getShiny() : state.getPokemon().getShiny();
        return shiny == 2 ? tr("Square") : shiny == 1 ? tr("Star") : tr("No");
    }
    case 5:
        return QString::fromStdString(Translator::getNature(isSearcherState ? state.getSearcherPokemon().getNature() : state.getPokemon().getNature()));
    case 6:
        return QString("%1: %2")
            .arg(isSearcherState ? state.getSearcherPokemon().getAbility() : state.getPokemon().getAbility())
            .arg(QString::fromStdString(Translator::getAbility(isSearcherState ? state.getSearcherPokemon().getAbilityIndex()
                                                                               : state.getPokemon().getAbilityIndex())));
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
        return showStats ? (isSearcherState ? state.getSearcherPokemon().getStat(column - 7) : state.getPokemon().getStat(column - 7))
                         : (isSearcherState ? state.getSearcherPokemon().getIV(column - 7) : state.getPokemon().getIV(column - 7));
    case 13:
        return QString::fromStdString(
            Translator::getHiddenPower(isSearcherState ? state.getSearcherPokemon().getHiddenPower() : state.getPokemon().getHiddenPower()));
    case 14:
        return isSearcherState ? state.getSearcherPokemon().getHiddenPowerStrength() : state.getPokemon().getHiddenPowerStrength();
    case 15:
        return QString::fromStdString(Translator::getGender(isSearcherState ? state.getSearcherPokemon().getGender() : state.getPokemon().getGender()));
    case 16:
        return QString::fromStdString(Translator::getCharacteristic(isSearcherState ? state.getSearcherPokemon().getCharacteristic()
                                                                                   : state.getPokemon().getCharacteristic(),
                                                                    CharacteristicGeneration::Gen4));
    }

    return QVariant();
}

QVariant PokeRadarModel4::getPokemonHeader(int section) const
{
    switch (section)
    {
    case 0:
        return tr("Item");
    case 1:
        return tr("Slot");
    case 2:
        return tr("Level");
    case 3:
        return tr("PID");
    case 4:
        return tr("Shiny");
    case 5:
        return tr("Nature");
    case 6:
        return tr("Ability");
    case 7:
        return tr("HP");
    case 8:
        return tr("Atk");
    case 9:
        return tr("Def");
    case 10:
        return tr("SpA");
    case 11:
        return tr("SpD");
    case 12:
        return tr("Spe");
    case 13:
        return tr("Hidden");
    case 14:
        return tr("Power");
    case 15:
        return tr("Gender");
    case 16:
        return tr("Characteristic");
    }

    return QVariant();
}

int PokeRadarModel4::mapGeneratorColumn(int column) const
{
    return column;
}

QString PokeRadarModel4::getSkip(const PokeRadarState &state) const
{
    auto format = [](u8 skip) { return skip == 0 ? QStringLiteral("-") : QString("+%1").arg(skip); };
    QString suffix = state.hasStepEncounter() ? QStringLiteral(" !") : QString();
    if (state.getNoGraceSkip() == state.getGraceSkip())
    {
        return format(state.getNoGraceSkip()) + suffix;
    }

    return QStringLiteral("%1 / %2%3").arg(format(state.getGraceSkip()), format(state.getNoGraceSkip()), suffix);
}

QString PokeRadarModel4::getCoordinates(const PokeRadarState &state, int type) const
{
    return getCoordinates(state.getPatches(), state.getPatchesVisible(), type);
}

QString PokeRadarModel4::getCoordinates(const std::array<PokeRadarPatch, 4> &statePatches, bool visible, int type) const
{
    if (!visible)
    {
        return QStringLiteral("-");
    }

    std::vector<PokeRadarPatch> patches;
    for (const auto &patch : statePatches)
    {
        if (!patch.active)
        {
            continue;
        }

        bool include = type == 3 ? patch.shiny : type == 2 ? patch.continueChain : patch.strong == (type == 1);
        if (include)
        {
            patches.emplace_back(patch);
        }
    }

    std::ranges::sort(patches, {}, [](const PokeRadarPatch &patch) { return std::pair { patch.y, patch.x }; });

    QStringList coordinates;
    for (const auto &patch : patches)
    {
        coordinates.append(QString("%1%2").arg(QChar('A' + patch.x)).arg(patch.y));
    }

    return coordinates.empty() ? QStringLiteral("-") : coordinates.join(QStringLiteral(", "));
}

QString PokeRadarModel4::getResults(const PokeRadarState &state) const
{
    QStringList results;
    for (PokeRadarResult result : state.getResults())
    {
        switch (result)
        {
        case PokeRadarResult::ManualActivation:
            results.append(tr("Manual"));
            break;
        case PokeRadarResult::Capture:
            results.append(tr("Capture"));
            break;
        case PokeRadarResult::Defeat:
            results.append(tr("Defeat"));
            break;
        }
    }

    return results.empty() ? QStringLiteral("-") : results.join(QStringLiteral(" / "));
}

static QString formatPatchOptions(const PokeRadarPatchOptions &options)
{
    std::map<u32, QStringList> coordinatesByAdvance;
    for (const auto &[advance, y, x] : options)
    {
        coordinatesByAdvance[advance].append(QString("%1%2").arg(QChar('A' + x)).arg(y));
    }

    std::vector<std::pair<QString, QStringList>> groups;
    for (const auto &[advance, coordinates] : coordinatesByAdvance)
    {
        QString coordinateKey = coordinates.join(QStringLiteral("+"));
        auto group = std::ranges::find(groups, coordinateKey, &std::pair<QString, QStringList>::first);
        if (group == groups.end())
        {
            groups.emplace_back(coordinateKey, QStringList {});
            group = std::prev(groups.end());
        }
        group->second.append(QString::number(advance));
    }

    QStringList output;
    for (auto &[coordinates, advances] : groups)
    {
        output.append(QStringLiteral("%1 (%2)").arg(coordinates, advances.join(QStringLiteral("/"))));
    }

    return output.join(QStringLiteral(", "));
}

QString PokeRadarModel4::getTargetPatches(const PokeRadarState &state) const
{
    if (!state.hasDisplayPatchType())
    {
        return QStringLiteral("-");
    }

    QString shared = formatPatchOptions(state.getSharedPatchOptions());
    if (shared.isEmpty())
    {
        return QStringLiteral("-");
    }

    const auto &extras = state.getExtraPatchOptions();
    return extras.empty() ? shared : QStringLiteral("%1 - [%2]").arg(shared, formatPatchOptions(extras));
}

static QString formatExtraPatchLeads(const PokeRadarPatchLeadOptions &options)
{
    std::map<u64, PokeRadarPatchOptions> optionsByLead;
    for (const auto &[option, mask] : options)
    {
        optionsByLead[mask].insert(option);
    }

    QStringList lines;
    constexpr u64 noneMask = getLeadFlag(Lead::None);
    for (const auto &[mask, patches] : optionsByLead)
    {
        QString leads = LeadDisplay::getLeadName(mask & ~noneMask, true, true);
        if ((mask & noneMask) != 0 && (mask & ~noneMask) != 0)
        {
            leads.prepend(LeadDisplay::getLeadName(noneMask) + QStringLiteral(" / "));
        }
        lines.append(QStringLiteral("%1: %2").arg(formatPatchOptions(patches), leads));
    }
    return lines.join(QLatin1Char('\n'));
}

QString PokeRadarModel4::getTargetPatchesTooltip(const PokeRadarState &state) const
{
    const auto &capture = state.getExtraPatchLeads(PokeRadarResult::Capture);
    const auto &defeat = state.getExtraPatchLeads(PokeRadarResult::Defeat);
    if (capture.empty())
    {
        return formatExtraPatchLeads(defeat);
    }
    if (defeat.empty() || capture == defeat)
    {
        return formatExtraPatchLeads(capture);
    }

    return QStringLiteral("%1\n%2\n\n%3\n%4").arg(tr("Capture"), formatExtraPatchLeads(capture), tr("Defeat"), formatExtraPatchLeads(defeat));
}

void PokeRadarModel4::setShowStats(bool flag)
{
    showStats = flag;
    if (rowCount() == 0)
    {
        return;
    }

    int first = searcher ? 17 : 20;
    emit dataChanged(index(0, first), index(rowCount() - 1, first + 5), { Qt::DisplayRole });
}

void PokeRadarModel4::setShowSearcherBattleAdvances(bool flag)
{
    if (showSearcherBattleAdvances == flag)
    {
        return;
    }

    showSearcherBattleAdvances = flag;
    emit headerDataChanged(Qt::Horizontal, 4, 4);
    if (rowCount() != 0)
    {
        emit dataChanged(index(0, 4), index(rowCount() - 1, 4), { Qt::DisplayRole });
    }
}
