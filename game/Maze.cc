//
// Created by zr on 23-2-27.
//

#include "Maze.h"
#include "util/Math.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <random>
#include <stdexcept>

namespace TankTrouble
{
    static constexpr int dx[] = {0, -1, 0, 1};
    static constexpr int dy[] = {-1, 0, 1, 0};

    void Maze::generate()
    {
        map = std::vector(MAX_GRID_ID, std::vector<int>(MAX_GRID_ID, 0));
        bool vis[HORIZON_GRID_NUMBER][VERTICAL_GRID_NUMBER]{};
        std::vector<std::pair<Grid, Grid>> walls;
        vis[0][0] = 1;
        walls.emplace_back(Grid(0, 0), Grid(1, 0));
        while(!walls.empty())
        {
            int n = util::getRandomNumber(0, walls.size() - 1);
            std::pair<Grid, Grid> wall = walls[n];
            walls.erase(walls.begin() + n);
            if(!vis[wall.second.x][wall.second.y])
            {
                map[wall.first.id()][wall.second.id()] = map[wall.second.id()][wall.first.id()] = 1;
                vis[wall.second.x][wall.second.y] = 1;
            }
            for(int i = 0; i < 4; i++)
            {
                int nx = wall.second.x + dx[i];
                int ny = wall.second.y + dy[i];
                if(nx < 0 || nx >= HORIZON_GRID_NUMBER || ny < 0 || ny >= VERTICAL_GRID_NUMBER)
                    continue;
                if(vis[nx][ny]) continue;
                Grid next(nx, ny);
                if(map[wall.second.id()][next.id()] == 0)
                    walls.emplace_back(wall.second, next);
            }
        }
    }

    namespace
    {
        constexpr int MaxSpawnCount = 4;
        constexpr int MinOpponentDistance = 4;
        constexpr int PreferredOpponentDistance = 9;
        using Exits = std::array<std::vector<int>, MAX_GRID_ID>;
        using Distances = std::array<std::array<int, MAX_GRID_ID>, MAX_GRID_ID>;

        Distances corridorDistances(const Exits& exits)
        {
            Distances distances;
            std::vector<int> queue;
            queue.reserve(MAX_GRID_ID);
            for(int start = 0; start < MAX_GRID_ID; ++start)
            {
                auto& from = distances[start];
                from.fill(-1);
                from[start] = 0;
                queue.clear();
                queue.push_back(start);
                for(size_t i = 0; i < queue.size(); ++i)
                {
                    const int cell = queue[i];
                    for(int next : exits[cell])
                    {
                        if(from[next] >= 0)
                            continue;
                        from[next] = from[cell] + 1;
                        queue.push_back(next);
                    }
                }
            }
            return distances;
        }

        bool chooseSpawnCells(const std::vector<int>& candidates, const Distances& distances,
                              size_t first, size_t count, int maxNearest, std::vector<int>& selected)
        {
            if(selected.size() == count)
            {
                for(int cell : selected)
                {
                    const auto nearby = [&](int other) { return other != cell && distances[cell][other] <= maxNearest; };
                    if(count > 1 && std::none_of(selected.begin(), selected.end(), nearby))
                        return false;
                }
                return true;
            }

            const size_t needed = count - selected.size();
            for(size_t i = first; i + needed <= candidates.size(); ++i)
            {
                const int cell = candidates[i];
                const auto compatible = [&](int other) {
                    const int x = std::abs(cell % HORIZON_GRID_NUMBER - other % HORIZON_GRID_NUMBER);
                    const int y = std::abs(cell / HORIZON_GRID_NUMBER - other / HORIZON_GRID_NUMBER);
                    const int steps = distances[cell][other];
                    // Equality with the axis distance means the whole aligned corridor is open.
                    const bool clearShot = (x == 0 || y == 0) && steps == x + y;
                    return steps >= MinOpponentDistance && !clearShot;
                };
                if(!std::all_of(selected.begin(), selected.end(), compatible))
                    continue;
                selected.push_back(cell);
                if(chooseSpawnCells(candidates, distances, i + 1, count, maxNearest, selected))
                    return true;
                selected.pop_back();
            }
            return false;
        }
    }

    std::vector<Object::PosInfo> Maze::spawnPositions(int count) const
    {
        if(count < 0 || count > MaxSpawnCount)
            throw std::invalid_argument("a maze supports zero to four tanks");
        if(count == 0)
            return {};
        if(map.empty())
            throw std::logic_error("generate the maze before placing tanks");

        Exits exits;
        std::vector<int> candidates;
        for(int cell = 0; cell < MAX_GRID_ID; ++cell)
        {
            for(int neighbor = 0; neighbor < MAX_GRID_ID; ++neighbor)
                if(map[cell][neighbor])
                    exits[cell].push_back(neighbor);
            if(!exits[cell].empty())
                candidates.push_back(cell);
        }

        static thread_local std::mt19937 random(std::random_device{}());
        std::shuffle(candidates.begin(), candidates.end(), random);
        const auto distances = corridorDistances(exits);
        std::vector<int> selected;
        // Prefer a nearby encounter for each seat, then allow the full maze if necessary.
        if(!chooseSpawnCells(candidates, distances, 0, count, PreferredOpponentDistance, selected) &&
           !chooseSpawnCells(candidates, distances, 0, count, MAX_GRID_ID, selected))
            throw std::logic_error("maze has no valid spawn group");

        std::shuffle(selected.begin(), selected.end(), random);
        std::vector<Object::PosInfo> positions;
        for(int cell : selected)
        {
            const auto& neighbors = exits[cell];
            std::uniform_int_distribution<size_t> pick(0, neighbors.size() - 1);
            const int neighbor = neighbors[pick(random)];
            const int x = cell % HORIZON_GRID_NUMBER, y = cell / HORIZON_GRID_NUMBER;
            const util::Vec heading(neighbor % HORIZON_GRID_NUMBER - x, neighbor / HORIZON_GRID_NUMBER - y);
            positions.emplace_back(util::Vec(MAP_GRID_TO_REAL(x, y)), util::vector2Angle(heading));
        }
        return positions;
    }

    std::vector<std::pair<util::Vec, util::Vec>> Maze::getBlockPositions()
    {
        std::vector<std::pair<util::Vec, util::Vec>> blocks;
        for(int y = 0; y < VERTICAL_GRID_NUMBER; y++)
            for(int x = 0; x < HORIZON_GRID_NUMBER - 1; x++)
                if(map[Grid(x, y).id()][Grid(x + 1, y).id()] == 0)
                    blocks.emplace_back(util::Vec((x + 1) * GRID_SIZE, y * GRID_SIZE),
                                        util::Vec((x + 1) * GRID_SIZE, (y + 1) * GRID_SIZE));
        for(int x = 0; x < HORIZON_GRID_NUMBER; x++)
            for(int y = 0; y < VERTICAL_GRID_NUMBER - 1; y++)
                if(map[Grid(x, y).id()][Grid(x, y + 1).id()] == 0)
                    blocks.emplace_back(util::Vec(x * GRID_SIZE, (y + 1) * GRID_SIZE),
                                        util::Vec((x + 1) * GRID_SIZE, (y + 1) * GRID_SIZE));
        return blocks;
    }
}