// Installed from simulator/include/unit_ref.h. Edit that source, then reinstall.

#pragma once

// Identifies a unit in the same owner-qualified shape used by every portable block boundary.
struct UnitRef
{
    i8 owner;
    i32 id;
    // Orders references deterministically for indexes and canonical ranges.
    bool operator<(const UnitRef& other) const { return owner != other.owner ? owner < other.owner : id < other.id; }
    // Compares both owner-qualified components.
    bool operator==(const UnitRef& other) const { return owner == other.owner && id == other.id; }
    // Compares both owner-qualified components for inequality.
    bool operator!=(const UnitRef& other) const { return !(*this == other); }
};

// Identifies a city in the same owner-qualified shape used by every portable block boundary.
struct CityRef
{
    i8 owner;
    i32 id;
    // Orders references deterministically for indexes and canonical ranges.
    bool operator<(const CityRef& other) const { return owner != other.owner ? owner < other.owner : id < other.id; }
    // Compares both owner-qualified components.
    bool operator==(const CityRef& other) const { return owner == other.owner && id == other.id; }
};
