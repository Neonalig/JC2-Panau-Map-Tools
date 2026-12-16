#include "../src/Completion.cpp"
#include <cstdio>

namespace
{
template<typename T> void Put(Address at, T value)
{
    *reinterpret_cast<T*>(at) = value;
}

bool CheckObjects(Progress& progress)
{
    BYTE storage[32]{}, head[40]{}, node[40]{};
    const auto tree = reinterpret_cast<Address>(storage);
    const auto sentinel = reinterpret_cast<Address>(head);
    const auto entry = reinterpret_cast<Address>(node);
    Put(tree + 4, sentinel);
    Put(tree + 8, 1u);
    Put(sentinel + 4, entry);
    Put(entry, sentinel);
    Put(entry + 8, sentinel);
    Put(entry + 0x10, Key{42});
    if (!ReadTree(tree, false, progress.resources) || progress.resources.count(42) != 1)
        return false;
    if (!ReadTree(tree, true, progress.triggers) || !progress.triggers.empty())
        return false;
    Put(entry + 0x19, BYTE{1});
    Put(entry + 0x10, Key{43});
    if (!ReadTree(tree, true, progress.triggers) || progress.triggers.count(43) != 1)
        return false;
    Put(entry + 8, entry);
    if (ReadTree(tree, true, progress.triggers))
        return false;

    Key data[]{44, 45, UINT64_MAX};
    BYTE bits[]{1};
    Put(tree, reinterpret_cast<Address>(data));
    Put(tree + 4, reinterpret_cast<Address>(bits));
    Put(tree + 8, 3u);
    return ReadBits(tree, progress) && progress.bits.count(44) == 1 && progress.unset.count(45) == 1;
}

bool CheckSettlements(Progress& progress)
{
    BYTE icon[256]{}, handler[64]{}, owners[80]{}, info[64]{};
    const auto row = reinterpret_cast<Address>(icon);
    const auto table = reinterpret_cast<Address>(handler);
    Address list[]{row};
    Put(table, reinterpret_cast<Address>(list));
    Put(table + 4, reinterpret_cast<Address>(list + 1));
    Put(table + 0x14, 2u);
    Put(table + 0x18, reinterpret_cast<Address>(owners));
    Put(row + 0x54, 1u);
    Put(row + 0x62, WORD{6});
    Put(row + 0x60, WORD{7});
    if (!ReadSettlements(table, table, false, true, progress) || !progress.reveal.empty())
        return false;
    owners[48] = 1;
    if (!ReadSettlements(table, table, false, true, progress) || progress.reveal[1] != 1)
        return false;
    Put(row + 8, reinterpret_cast<Address>(info));
    Put(reinterpret_cast<Address>(info) + 4, WORD{32});
    Put(row + 0x20, 99u);
    Put(row + 0x30, 0x24u);
    return ReadSettlements(table, table, true, true, progress) && progress.reveal[99] == 1;
}
}

int main(int argc, char** argv)
{
    if (argc != 2 || LoadCatalog(argv[1]).size() != 5364 || !LoadCatalog("missing.csv").empty())
        return 1;
    if (Reveal(0, 4, true) != 0 || Reveal(2, 4, true) != 0 || Reveal(3, 4, true) < 0.7f ||
        Reveal(4, 4, true) != 0 || Reveal(9, 10, true) != 1 || Reveal(0, 4, false) != 1 || Reveal(4, 4, false) != 0)
        return 2;
    Progress progress;
    if (!CheckObjects(progress) || !CheckSettlements(progress))
        return 3;
    const auto filtered = Filter({{42, 1, 'R', 0, 0}, {43, 1, 'T', 0, 0}, {44, 1, 'B', 0, 0},
        {45, 1, 'I', 0, 0}, {99, 1, 'R', 11, 12}, {222, 3, 'R', 30, 80}, {777, 99, 'T', 19, 20}}, progress);
    if (filtered.size() != 2 || !filtered[0].resource || filtered[0].x != 11 || filtered[1].resource)
        return 4;
    std::puts("Checked settlement discovery, completion, save records and the point catalog.");
    return 0;
}
