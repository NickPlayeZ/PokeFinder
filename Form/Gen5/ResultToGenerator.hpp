#ifndef RESULTTOGENERATOR_HPP
#define RESULTTOGENERATOR_HPP

#include <Core/Enum/Lead.hpp>
#include <Core/Gen5/Profile5.hpp>
#include <Core/Parents/States/State.hpp>
#include <Core/Util/Utilities.hpp>
#include <Form/Controls/ComboMenu.hpp>
#include <Form/Controls/TableView.hpp>
#include <Form/Controls/TextBox.hpp>
#include <Form/Gen5/Profile/ProfileDisplay5.hpp>
#include <QMessageBox>
#include <QTimer>
#include <algorithm>
#include <bit>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace ResultToGenerator5
{
inline void showUnavailableProfile(QWidget *parent)
{
    QMessageBox::information(parent, QObject::tr("Highlight in Generator"),
                             QObject::tr("The Adjacent Seeds profile is unavailable in this Generator."));
}

inline bool selectHighlightProfile(ProfileDisplay5 *display, const Profile5 &profile)
{
    if (display->setProfile(profile))
    {
        return true;
    }
    showUnavailableProfile(display);
    return false;
}

inline u32 getMaxAdvances(u64 seed, u32 targetAdvance, u32 padding, const Profile5 &profile)
{
    u32 initialAdvance = Utilities5::initialAdvances(seed, profile);
    return (targetAdvance >= initialAdvance ? targetAdvance - initialAdvance : 0) + padding;
}

inline std::optional<std::pair<u32, u32>> expandAdvanceRange(u64 seed, u32 first, u32 last, const Profile5 &profile,
                                                           u32 initial, u32 max, QWidget *parent)
{
    const u32 startup = Utilities5::initialAdvances(seed, profile);
    if (first < startup)
    {
        QMessageBox::information(parent, QObject::tr("Highlight in Generator"),
                                 QObject::tr("The match starts before the first advance available with the Generator's current profile."));
        return std::nullopt;
    }

    const u32 expandedInitial = std::min(initial, first - startup);
    const u64 expandedEnd = std::max<u64>(static_cast<u64>(initial) + max, last - startup);
    const u32 expandedMax = std::min<u64>(expandedEnd - expandedInitial, std::numeric_limits<u32>::max());
    return std::pair(expandedInitial, expandedMax);
}

inline void markAdvanceRange(TableView *table, u32 first, u32 last)
{
    std::vector<u32> advances(last - first + 1);
    std::iota(advances.begin(), advances.end(), first);
    table->setTargetAdvances(advances);
}

inline void scrollToFirstMarkedAdvance(TableView *table)
{
    // Let the generator tab and its table finish opening before positioning the results.
    QTimer::singleShot(0, table, [table] {
        const auto *model = table->model();
        for (int row = 0; row < model->rowCount(); ++row)
        {
            const QModelIndex index = model->index(row, 0);
            if (table->isTargetIndex(index))
            {
                table->scrollTo(index, QAbstractItemView::PositionAtCenter);
                return;
            }
        }
    });
}

inline bool prepareSeedHighlight(u64 seed, u32 first, u32 last, const Profile5 &profile, TextBox *seedBox, TextBox *initialBox,
                                 TextBox *maxBox, TableView *table)
{
    const u32 initial = initialBox->getUInt();
    const u32 max = maxBox->getUInt();
    const auto range = expandAdvanceRange(seed, first, last, profile, initial, max, table);
    if (!range)
    {
        return false;
    }

    seedBox->setText(QString::number(seed, 16).toUpper());
    if (range->first != initial)
    {
        initialBox->setText(QString::number(range->first));
    }
    if (range->second != max)
    {
        maxBox->setText(QString::number(range->second));
    }
    markAdvanceRange(table, first, last);
    return true;
}

inline void setPreferredLead(ComboMenu *comboMenu, u64 leadMask, u8 nature)
{
    if (leadMask == 0 || (leadMask & getLeadFlag(Lead::None)) != 0)
    {
        comboMenu->setCheckedData({ toInt(Lead::None) });
        return;
    }

    constexpr u64 synchronizeMask = (1ULL << 25) - 1;
    if ((leadMask & synchronizeMask) != 0)
    {
        u8 selectedNature = nature;
        if ((leadMask & getLeadFlag(static_cast<Lead>(selectedNature))) == 0)
        {
            selectedNature = static_cast<u8>(std::countr_zero(leadMask & synchronizeMask));
        }
        comboMenu->setCheckedData({ selectedNature });
        return;
    }

    constexpr Lead order[] = { Lead::CuteCharmF, Lead::CuteCharmM, Lead::ArenaTrap, Lead::CompoundEyes, Lead::FlashFire,
                               Lead::Harvest, Lead::Intimidate, Lead::KeenEye, Lead::MagnetPull, Lead::Pressure,
                               Lead::RockSmashMagnetPull, Lead::RockSmashSuctionCups, Lead::RockSmashSuperLuck,
                               Lead::SereneGrace, Lead::Static, Lead::StormDrain, Lead::SuctionCups };
    for (Lead lead : order)
    {
        if ((leadMask & getLeadFlag(lead)) != 0)
        {
            comboMenu->setCheckedData({ toInt(lead) });
            return;
        }
    }
}
}

#endif // RESULTTOGENERATOR_HPP
