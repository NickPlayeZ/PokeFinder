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

#ifndef ADJACENTSEEDSSTATE_HPP
#define ADJACENTSEEDSSTATE_HPP

#include <Core/Global.hpp>
#include <Core/Util/DateTime.hpp>
#include <array>
#include <optional>

enum class Buttons : u16;

enum class AdjacentSeedType : u8
{
    Normal,
    Roamer,
    Other
};

class AdjacentSeedsState
{
public:
    struct IVData
    {
        u32 advance;
        std::array<u8, 6> values;
    };

    AdjacentSeedsState(u64 seed, const DateTime &dateTime, Buttons buttons, u16 timer0, u8 vcount,
                       const std::optional<IVData> &ivData, u32 pidAdvance, bool target) :
        seed(seed),
        dateTime(dateTime),
        buttons(buttons),
        timer0(timer0),
        vcount(vcount),
        ivData(ivData),
        pidAdvance(pidAdvance),
        target(target)
    {
    }

    Buttons getButtons() const
    {
        return buttons;
    }

    DateTime getDateTime() const
    {
        return dateTime;
    }

    const std::optional<IVData> &getIVData() const
    {
        return ivData;
    }

    u32 getPIDAdvance() const
    {
        return pidAdvance;
    }

    u64 getSeed() const
    {
        return seed;
    }

    u16 getTimer0() const
    {
        return timer0;
    }

    u8 getVCount() const
    {
        return vcount;
    }

    bool isTarget() const
    {
        return target;
    }

private:
    u64 seed;
    DateTime dateTime;
    Buttons buttons;
    u16 timer0;
    u8 vcount;
    std::optional<IVData> ivData;
    u32 pidAdvance;
    bool target;
};

#endif // ADJACENTSEEDSSTATE_HPP
