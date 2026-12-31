#include "PandaUI/Layout/LayoutConstraint.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// The solver of solveConstraints. It stands on the rectangles alone: this file includes nothing
// of the views, of a window or of a renderer, and is built into a program by itself.
//
// An item has four unknowns: its left edge, its top edge, its width and its height. A condition
// is a row over them, with a column of its own for what it leaves open — the slack of an
// inequality, the two deviations of a preference —, each zero or more. Every unknown is first
// written through the others by a row that names it (elimination). What is left are rows over
// those columns alone: a linear program, solved by the simplex method level by level — the
// required conditions (can they hold at all), then the deviations of each priority from the
// highest down. A level that is settled is closed: whatever would make it worse stays at zero
// from then on, so a lower level chooses only among what the higher ones left equal. What can
// still move after the last level is a choice nobody made, and is said so.
//
// The entering column of a step is the first that helps and the leaving row the first among the
// nearest (the rule of Bland): the method does not go round in circles, and the same conditions
// take the same steps.

namespace PandaUI {

namespace {

    constexpr double NOTHING = 1e-9; // what the arithmetic leaves of a zero
    constexpr double NEAR = 1e-7;    // in points: a condition this near holds, a step this short is none

    constexpr size_t UNKNOWNS = 4; // of an item: its left edge, its top edge, its width, its height

    const char *unknownName(size_t unknown) {
        static const char *const names[UNKNOWNS] = {"left edge", "top edge", "width", "height"};
        return names[unknown % UNKNOWNS];
    }

    std::string text(double value) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.6g", value);
        return buffer;
    }

    std::string text(LayoutID item) {
        return "item " + std::to_string(item);
    }

    bool isNumber(float value) {
        return std::isfinite(value);
    }

    struct Matrix {
        size_t rows = 0, columns = 0;
        std::vector<double> cells;

        void resize(size_t rowCount, size_t columnCount) {
            rows = rowCount;
            columns = columnCount;
            cells.assign(rows * columns, 0.0);
        }
        double *operator[](size_t row) {
            return cells.data() + row * columns;
        }
        const double *operator[](size_t row) const {
            return cells.data() + row * columns;
        }
    };

    enum class Kind : uint8_t {
        Equal,
        AtLeast,
        AtMost,
    };

    // A condition over the unknowns: the sum of its terms (kind) its right side.
    struct Condition {
        struct Term {
            size_t unknown = 0;
            double factor = 0.0;
        };
        Term terms[4];
        size_t termCount = 0;
        double rightSide = 0.0;
        Kind kind = Kind::Equal;
        float priority = LayoutPriority::REQUIRED;
        int constraint = -1;   // its place among those given; -1 — a size is zero or more
        size_t item = 0;       // of such a one: the item
        int own[2] = {-1, -1}; // its columns: no other row has them before the elimination

        bool isRequired() const {
            return priority >= LayoutPriority::REQUIRED;
        }
        void add(size_t unknown, double factor) {
            for (size_t index = 0; index < termCount; ++index) {
                if (terms[index].unknown == unknown) {
                    terms[index].factor += factor;
                    return;
                }
            }
            terms[termCount++] = {unknown, factor};
        }
    };

    class Solver {
    public:
        Solver(
            const std::vector<LayoutKnownRect> &known,
            const std::vector<LayoutID> &items,
            const std::vector<LayoutConstraint> &constraints,
            const LayoutSolverLimits &limits
        )
            : m_known(known)
            , m_items(items)
            , m_constraints(constraints)
            , m_limits(limits) {}

        LayoutSolution run() {
            if (read() && eliminate() && makeProgram() && meetRequired() && settleLevels() && isOnlyOne()) { write(); }
            return std::move(m_solution);
        }

    private:
        enum class End {
            Optimal,
            Unbounded,
            Moved,
            OverLimit,
        };

        /* ------------------------------ What was asked ------------------------------ */

        bool fail(LayoutStatus status, std::string message, LayoutID item = 0, int constraint = -1) {
            m_solution.diagnostic = {status, std::move(message), item, constraint};
            m_solution.rects.clear();
            return false;
        }

        bool invalid(int constraint, const std::string &what, LayoutID item = 0) {
            return fail(
                LayoutStatus::InvalidInput, "condition " + std::to_string(constraint) + " " + what, item, constraint
            );
        }

        // The terms of an anchor, times a factor, into a condition: of an item that is looked for
        // its unknowns, of a known rectangle a number, which goes to the right side.
        bool addAnchor(Condition &condition, const LayoutAnchor &anchor, double factor, int constraint) {
            if (static_cast<unsigned>(anchor.attribute) > static_cast<unsigned>(LayoutAttribute::Height)) {
                return invalid(constraint, "names an attribute there is none of", anchor.item);
            }
            const auto item = m_itemIndex.find(anchor.item);
            if (item != m_itemIndex.end()) {
                const size_t left = item->second * UNKNOWNS, top = left + 1, width = left + 2, height = left + 3;
                switch (anchor.attribute) {
                    case LayoutAttribute::Left: condition.add(left, factor); break;
                    case LayoutAttribute::Right:
                        condition.add(left, factor);
                        condition.add(width, factor);
                        break;
                    case LayoutAttribute::Top: condition.add(top, factor); break;
                    case LayoutAttribute::Bottom:
                        condition.add(top, factor);
                        condition.add(height, factor);
                        break;
                    case LayoutAttribute::CenterX:
                        condition.add(left, factor);
                        condition.add(width, factor * 0.5);
                        break;
                    case LayoutAttribute::CenterY:
                        condition.add(top, factor);
                        condition.add(height, factor * 0.5);
                        break;
                    case LayoutAttribute::Width: condition.add(width, factor); break;
                    case LayoutAttribute::Height: condition.add(height, factor); break;
                }
                return true;
            }
            const auto known = m_knownRects.find(anchor.item);
            if (known == m_knownRects.end()) {
                return invalid(
                    constraint, "names " + text(anchor.item) + ", which is neither looked for nor known", anchor.item
                );
            }
            const Rect &rect = known->second;
            double value = 0.0;
            switch (anchor.attribute) {
                case LayoutAttribute::Left: value = rect.origin.x; break;
                case LayoutAttribute::Right: value = double(rect.origin.x) + rect.size.width; break;
                case LayoutAttribute::Top: value = rect.origin.y; break;
                case LayoutAttribute::Bottom: value = double(rect.origin.y) + rect.size.height; break;
                case LayoutAttribute::CenterX: value = rect.origin.x + rect.size.width * 0.5; break;
                case LayoutAttribute::CenterY: value = rect.origin.y + rect.size.height * 0.5; break;
                case LayoutAttribute::Width: value = rect.size.width; break;
                case LayoutAttribute::Height: value = rect.size.height; break;
            }
            condition.rightSide -= factor * value;
            return true;
        }

        bool read() {
            for (size_t index = 0; index < m_items.size(); ++index) {
                const LayoutID item = m_items[index];
                if (item == 0) {
                    return fail(LayoutStatus::InvalidInput, "an item to look for has the ID 0, which names nothing");
                }
                if (!m_itemIndex.emplace(item, index).second) {
                    return fail(LayoutStatus::InvalidInput, text(item) + " is given twice", item);
                }
            }
            for (const LayoutKnownRect &known : m_known) {
                const Rect &rect = known.rect;
                if (known.item == 0) {
                    return fail(LayoutStatus::InvalidInput, "a known rectangle has the ID 0, which names nothing");
                }
                if (!isNumber(rect.origin.x) || !isNumber(rect.origin.y) || !isNumber(rect.size.width) ||
                    !isNumber(rect.size.height)) {
                    return fail(
                        LayoutStatus::InvalidInput,
                        "the known rectangle of " + text(known.item) + " has a value that is not a number",
                        known.item
                    );
                }
                if (rect.size.width < 0.f || rect.size.height < 0.f) {
                    return fail(
                        LayoutStatus::InvalidInput,
                        "the known rectangle of " + text(known.item) + " has a size below zero",
                        known.item
                    );
                }
                if (m_itemIndex.count(known.item) != 0 || !m_knownRects.emplace(known.item, rect).second) {
                    return fail(LayoutStatus::InvalidInput, text(known.item) + " is given twice", known.item);
                }
            }

            m_conditions.reserve(m_constraints.size() + m_items.size() * 2);
            for (size_t index = 0; index < m_constraints.size(); ++index) {
                const LayoutConstraint &constraint = m_constraints[index];
                const int place = static_cast<int>(index);
                if (!isNumber(constraint.multiplier)) {
                    return invalid(place, "has a multiplier that is not a number");
                }
                if (!isNumber(constraint.constant)) { return invalid(place, "has a constant that is not a number"); }
                // Written so that what is not a number fails it too.
                if (!(constraint.priority > 0.f && constraint.priority <= LayoutPriority::REQUIRED)) {
                    return invalid(place, "has a priority that is not above 0 and up to 1000");
                }
                if (static_cast<unsigned>(constraint.relation) >
                    static_cast<unsigned>(LayoutRelation::GreaterThanOrEqual)) {
                    return invalid(place, "has a relation there is none of");
                }
                if (constraint.first.item == 0) { return invalid(place, "names no item"); }

                Condition condition;
                condition.constraint = place;
                condition.priority = constraint.priority;
                condition.rightSide = constraint.constant;
                condition.kind = constraint.relation == LayoutRelation::Equal                ? Kind::Equal
                                 : constraint.relation == LayoutRelation::GreaterThanOrEqual ? Kind::AtLeast
                                                                                             : Kind::AtMost;
                if (!addAnchor(condition, constraint.first, 1.0, place)) { return false; }
                if (constraint.second.item != 0 &&
                    !addAnchor(condition, constraint.second, -double(constraint.multiplier), place)) {
                    return false;
                }
                // What the two sides have in common is gone: `a.right == a.left + 10` is the width.
                size_t kept = 0;
                for (size_t term = 0; term < condition.termCount; ++term) {
                    if (std::abs(condition.terms[term].factor) > NOTHING) {
                        condition.terms[kept++] = condition.terms[term];
                    }
                }
                condition.termCount = kept;
                if (kept == 0) {
                    // It names nothing that is looked for: it holds or it does not, whatever is found.
                    const double value = condition.rightSide;
                    const bool holds = condition.kind == Kind::Equal     ? std::abs(value) <= NEAR
                                       : condition.kind == Kind::AtLeast ? value <= NEAR
                                                                         : value >= -NEAR;
                    if (!holds && condition.isRequired()) {
                        return fail(
                            LayoutStatus::Conflict,
                            "condition " + std::to_string(place) +
                                " is required and cannot hold: nothing that is looked for can change it",
                            constraint.first.item,
                            place
                        );
                    }
                    continue;
                }
                m_conditions.push_back(condition);
            }
            for (size_t item = 0; item < m_items.size(); ++item) {
                for (const size_t unknown : {item * UNKNOWNS + 2, item * UNKNOWNS + 3}) {
                    Condition condition;
                    condition.kind = Kind::AtLeast;
                    condition.item = item;
                    condition.add(unknown, 1.0);
                    m_conditions.push_back(condition);
                }
            }

            // The columns: the unknowns, then what each condition leaves open, then the right side.
            m_unknowns = m_items.size() * UNKNOWNS;
            for (Condition &condition : m_conditions) {
                if (!condition.isRequired()) {
                    condition.own[0] = static_cast<int>(m_open++);
                    condition.own[1] = static_cast<int>(m_open++);
                } else if (condition.kind != Kind::Equal) {
                    condition.own[0] = static_cast<int>(m_open++);
                }
            }
            const double rows = static_cast<double>(m_conditions.size());
            const double cells = rows * (m_unknowns + m_open + 1) + rows * (m_open + rows + 1);
            if (cells * sizeof(double) > static_cast<double>(m_limits.memory)) {
                return fail(
                    LayoutStatus::LimitExceeded,
                    "the conditions need " + text(cells * sizeof(double)) + " bytes of tables, more than the " +
                        std::to_string(m_limits.memory) + " allowed"
                );
            }

            m_table.resize(m_conditions.size(), m_unknowns + m_open + 1);
            m_level.assign(m_open, 0.f);
            for (size_t row = 0; row < m_conditions.size(); ++row) {
                const Condition &condition = m_conditions[row];
                double *cells = m_table[row];
                for (size_t term = 0; term < condition.termCount; ++term) {
                    cells[condition.terms[term].unknown] = condition.terms[term].factor;
                }
                cells[m_unknowns + m_open] = condition.rightSide;
                // sum - slack = right side of an "at least", sum + slack of an "at most"; a preference
                // has the deviation that makes up for what it misses by, and that is what costs.
                const auto column = [&](int own) -> double & { return cells[m_unknowns + static_cast<size_t>(own)]; };
                if (condition.isRequired()) {
                    if (condition.kind != Kind::Equal) {
                        column(condition.own[0]) = condition.kind == Kind::AtLeast ? -1.0 : 1.0;
                    }
                    continue;
                }
                switch (condition.kind) {
                    case Kind::Equal: // sum + below - above
                        column(condition.own[0]) = 1.0;
                        column(condition.own[1]) = -1.0;
                        m_level[static_cast<size_t>(condition.own[0])] = condition.priority;
                        m_level[static_cast<size_t>(condition.own[1])] = condition.priority;
                        break;
                    case Kind::AtLeast: // sum - slack + below
                        column(condition.own[0]) = -1.0;
                        column(condition.own[1]) = 1.0;
                        m_level[static_cast<size_t>(condition.own[1])] = condition.priority;
                        break;
                    case Kind::AtMost: // sum + slack - above
                        column(condition.own[0]) = 1.0;
                        column(condition.own[1]) = -1.0;
                        m_level[static_cast<size_t>(condition.own[1])] = condition.priority;
                        break;
                }
            }
            return true;
        }

        /* ------------------------------ The unknowns through the rest ------------------------------ */

        bool overLimit() {
            if (m_work <= m_limits.work) { return false; }
            fail(
                LayoutStatus::LimitExceeded,
                "the conditions take more work than the " + std::to_string(m_limits.work) + " steps allowed"
            );
            return true;
        }

        // Each unknown is given the row that says it best, and leaves every other row. An unknown
        // no row is left for is one the conditions do not say: it stays loose.
        bool eliminate() {
            const size_t rows = m_table.rows, columns = m_table.columns;
            m_definedBy.assign(m_unknowns, -1);
            m_defines.assign(rows, 0);
            for (size_t unknown = 0; unknown < m_unknowns; ++unknown) {
                int best = -1;
                double size = NOTHING;
                for (size_t row = 0; row < rows; ++row) {
                    const double value = std::abs(m_table[row][unknown]);
                    if (!m_defines[row] && value > size) {
                        size = value;
                        best = static_cast<int>(row);
                    }
                }
                if (best < 0) { continue; }
                double *pivot = m_table[static_cast<size_t>(best)];
                const double scale = pivot[unknown];
                for (size_t column = 0; column < columns; ++column) { pivot[column] /= scale; }
                pivot[unknown] = 1.0;
                for (size_t row = 0; row < rows; ++row) {
                    double *cells = m_table[row];
                    const double factor = cells[unknown];
                    if (cells == pivot || factor == 0.0) { continue; }
                    for (size_t column = 0; column < columns; ++column) { cells[column] -= factor * pivot[column]; }
                    cells[unknown] = 0.0;
                    m_work += columns;
                }
                m_defines[static_cast<size_t>(best)] = 1;
                m_definedBy[unknown] = best;
                if (overLimit()) { return false; }
            }
            return true;
        }

        /* ------------------------------ The program that is left ------------------------------ */

        std::string unmet(const Condition &condition) const {
            if (condition.constraint >= 0) {
                return "the required conditions cannot hold together: condition " +
                       std::to_string(condition.constraint) + " is left unmet";
            }
            return "the required conditions cannot hold together: they leave " + text(m_items[condition.item]) +
                   " a size below zero";
        }

        bool conflict(const Condition &condition) {
            const LayoutID item = condition.constraint >= 0
                                      ? m_constraints[static_cast<size_t>(condition.constraint)].first.item
                                      : m_items[condition.item];
            return fail(LayoutStatus::Conflict, unmet(condition), item, condition.constraint);
        }

        // The rows that define no unknown say something of the open columns alone. Each starts
        // with a column of its own in the basis where it has one of the right sign, and with an
        // artificial one — what a required condition misses by — where it has none.
        bool makeProgram() {
            struct Kept {
                size_t row = 0;
                double sign = 1.0;
                int basic = -1;
            };
            std::vector<Kept> kept;
            const size_t rightSide = m_unknowns + m_open;
            size_t artificial = 0;
            for (size_t row = 0; row < m_table.rows; ++row) {
                if (m_defines[row]) { continue; }
                const double *cells = m_table[row];
                double largest = 0.0;
                for (size_t open = 0; open < m_open; ++open) {
                    largest = std::max(largest, std::abs(cells[m_unknowns + open]));
                }
                const Condition &condition = m_conditions[row];
                if (largest <= NOTHING) {
                    // Nothing is left of it but a number: it says the same as the others, or what they deny.
                    if (std::abs(cells[rightSide]) > NEAR) { return conflict(condition); }
                    continue;
                }
                Kept entry;
                entry.row = row;
                const auto ownOfSign = [&](double sign) {
                    for (const int own : condition.own) {
                        if (own >= 0 && sign * cells[m_unknowns + static_cast<size_t>(own)] > 0.5) { return own; }
                    }
                    return -1;
                };
                if (std::abs(cells[rightSide]) <= 1e-12) {
                    // Either sign will do: the one that gives it a column of its own.
                    entry.sign = ownOfSign(1.0) >= 0 || ownOfSign(-1.0) < 0 ? 1.0 : -1.0;
                } else {
                    entry.sign = cells[rightSide] < 0.0 ? -1.0 : 1.0;
                }
                entry.basic = ownOfSign(entry.sign);
                if (entry.basic < 0) { ++artificial; }
                kept.push_back(entry);
            }

            m_columns = m_open + artificial;
            m_program.resize(kept.size(), m_columns + 1);
            m_source.resize(kept.size());
            m_basis.assign(kept.size(), -1);
            m_inBasis.assign(m_columns, 0);
            m_removed.assign(m_columns, 0);
            m_dead.assign(kept.size(), 0);
            size_t nextArtificial = m_open;
            for (size_t index = 0; index < kept.size(); ++index) {
                const Kept &entry = kept[index];
                const double *from = m_table[entry.row];
                double *to = m_program[index];
                for (size_t open = 0; open < m_open; ++open) {
                    const double value = entry.sign * from[m_unknowns + open];
                    to[open] = std::abs(value) < 1e-12 ? 0.0 : value;
                }
                to[m_columns] = std::max(0.0, entry.sign * from[rightSide]);
                m_source[index] = entry.row;
                const size_t basic = entry.basic >= 0 ? static_cast<size_t>(entry.basic) : nextArtificial++;
                if (entry.basic < 0) { to[basic] = 1.0; }
                m_basis[index] = static_cast<int>(basic);
                m_inBasis[basic] = 1;
            }
            return true;
        }

        /* ------------------------------ The simplex method ------------------------------ */

        void pivot(size_t row, size_t column, std::vector<double> *reduced) {
            const size_t width = m_columns + 1;
            double *pivotRow = m_program[row];
            const double scale = pivotRow[column];
            for (size_t index = 0; index < width; ++index) { pivotRow[index] /= scale; }
            pivotRow[column] = 1.0;
            for (size_t other = 0; other < m_program.rows; ++other) {
                double *cells = m_program[other];
                const double factor = cells[column];
                if (other == row || m_dead[other] || factor == 0.0) { continue; }
                for (size_t index = 0; index < width; ++index) { cells[index] -= factor * pivotRow[index]; }
                cells[column] = 0.0;
                if (cells[m_columns] < 0.0) { cells[m_columns] = 0.0; } // below zero by what the arithmetic leaves
                m_work += width;
            }
            if (reduced != nullptr) {
                const double factor = (*reduced)[column];
                for (size_t index = 0; index < m_columns; ++index) { (*reduced)[index] -= factor * pivotRow[index]; }
                (*reduced)[column] = 0.0;
            }
            m_inBasis[static_cast<size_t>(m_basis[row])] = 0;
            m_basis[row] = static_cast<int>(column);
            m_inBasis[column] = 1;
            m_work += width;
        }

        // What a unit of each column costs, with the rows of the basis taken into account.
        std::vector<double> reducedCosts(const std::vector<double> &costs) const {
            std::vector<double> reduced = costs;
            for (size_t row = 0; row < m_program.rows; ++row) {
                if (m_dead[row]) { continue; }
                const double cost = costs[static_cast<size_t>(m_basis[row])];
                if (cost == 0.0) { continue; }
                const double *cells = m_program[row];
                for (size_t column = 0; column < m_columns; ++column) { reduced[column] -= cost * cells[column]; }
            }
            for (size_t row = 0; row < m_program.rows; ++row) {
                if (!m_dead[row]) { reduced[static_cast<size_t>(m_basis[row])] = 0.0; }
            }
            return reduced;
        }

        // Makes the cost the least there can be. `untilItMoves` — stops before the first step that
        // would move the point, with the column that was to enter.
        End minimize(std::vector<double> &reduced, bool untilItMoves = false, size_t *entering = nullptr) {
            for (;;) {
                int enters = -1;
                for (size_t column = 0; column < m_columns; ++column) {
                    if (!m_removed[column] && !m_inBasis[column] && reduced[column] < -NOTHING) {
                        enters = static_cast<int>(column);
                        break;
                    }
                }
                if (enters < 0) { return End::Optimal; }
                if (entering != nullptr) { *entering = static_cast<size_t>(enters); }
                int leaves = -1;
                double least = 0.0;
                for (size_t row = 0; row < m_program.rows; ++row) {
                    const double factor = m_program[row][static_cast<size_t>(enters)];
                    if (m_dead[row] || factor <= NOTHING) { continue; }
                    const double ratio = m_program[row][m_columns] / factor;
                    const bool nearer = leaves < 0 || ratio < least - 1e-12;
                    const bool asNear = leaves >= 0 && std::abs(ratio - least) <= 1e-12;
                    if (nearer || (asNear && m_basis[row] < m_basis[static_cast<size_t>(leaves)])) {
                        least = leaves < 0 ? ratio : std::min(least, ratio);
                        leaves = static_cast<int>(row);
                    }
                }
                if (leaves < 0) { return End::Unbounded; }
                if (untilItMoves && least > NEAR) { return End::Moved; }
                pivot(static_cast<size_t>(leaves), static_cast<size_t>(enters), &reduced);
                if (m_work > m_limits.work) { return End::OverLimit; }
            }
        }

        /* ------------------------------ The levels ------------------------------ */

        bool meetRequired() {
            if (m_columns == m_open) { return true; } // every row began with a column of its own
            std::vector<double> costs(m_columns, 0.0);
            for (size_t column = m_open; column < m_columns; ++column) { costs[column] = 1.0; }
            std::vector<double> reduced = reducedCosts(costs);
            if (minimize(reduced) == End::OverLimit) { return !overLimit(); }
            for (size_t row = 0; row < m_program.rows; ++row) {
                if (static_cast<size_t>(m_basis[row]) >= m_open && m_program[row][m_columns] > NEAR) {
                    return conflict(m_conditions[m_source[row]]);
                }
            }
            // The artificial columns have done their work. One that is still in the basis, at zero,
            // gives its row to another column — or the row says nothing the others do not.
            for (size_t column = m_open; column < m_columns; ++column) { m_removed[column] = 1; }
            for (size_t row = 0; row < m_program.rows; ++row) {
                if (static_cast<size_t>(m_basis[row]) < m_open) { continue; }
                int other = -1;
                for (size_t column = 0; column < m_open && other < 0; ++column) {
                    if (!m_inBasis[column] && std::abs(m_program[row][column]) > NOTHING) {
                        other = static_cast<int>(column);
                    }
                }
                if (other < 0) {
                    m_inBasis[static_cast<size_t>(m_basis[row])] = 0;
                    m_dead[row] = 1;
                } else {
                    m_program[row][m_columns] = 0.0;
                    pivot(row, static_cast<size_t>(other), nullptr);
                }
            }
            return !overLimit();
        }

        // From the highest priority down: the deviations of a level are made as small as they
        // can be together, and what would make them larger never moves again.
        bool settleLevels() {
            std::vector<float> levels;
            for (const float level : m_level) {
                if (level > 0.f) { levels.push_back(level); }
            }
            std::sort(levels.begin(), levels.end(), [](float a, float b) { return a > b; });
            levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
            for (const float level : levels) {
                std::vector<double> costs(m_columns, 0.0);
                for (size_t column = 0; column < m_open; ++column) {
                    costs[column] = m_level[column] == level ? 1.0 : 0.0;
                }
                std::vector<double> reduced = reducedCosts(costs);
                if (minimize(reduced) == End::OverLimit) { return !overLimit(); }
                for (size_t column = 0; column < m_columns; ++column) {
                    if (!m_inBasis[column] && reduced[column] > NOTHING) { m_removed[column] = 1; }
                }
            }
            return true;
        }

        /* ------------------------------ Whether it is the only one ------------------------------ */

        double valueOf(size_t unknown) const {
            const int row = m_definedBy[unknown];
            if (row < 0) { return 0.0; }
            const double *cells = m_table[static_cast<size_t>(row)];
            double value = cells[m_unknowns + m_open];
            for (size_t index = 0; index < m_program.rows; ++index) {
                const size_t column = static_cast<size_t>(m_basis[index]);
                if (!m_dead[index] && column < m_open) {
                    value -= cells[m_unknowns + column] * m_program[index][m_columns];
                }
            }
            return value;
        }

        // The least (-1) or the most (+1) an unknown can be among what the levels left; none —
        // it has no end that way.
        std::optional<double> extreme(size_t unknown, double way) {
            const double *cells = m_table[static_cast<size_t>(m_definedBy[unknown])];
            std::vector<double> costs(m_columns, 0.0);
            for (size_t column = 0; column < m_open; ++column) { costs[column] = way * cells[m_unknowns + column]; }
            std::vector<double> reduced = reducedCosts(costs);
            if (minimize(reduced) != End::Optimal) { return std::nullopt; }
            return valueOf(unknown);
        }

        bool ambiguous(size_t unknown, const std::string &what) {
            const LayoutID item = m_items[unknown / UNKNOWNS];
            return fail(
                LayoutStatus::Ambiguous,
                "the conditions do not say the " + std::string(unknownName(unknown)) + " of " + text(item) + ": " +
                    what,
                item
            );
        }

        bool isOnlyOne() {
            for (size_t unknown = 0; unknown < m_unknowns; ++unknown) {
                if (m_definedBy[unknown] < 0) { return ambiguous(unknown, "none of them names it"); }
            }
            // Whatever is neither in the basis nor closed is at zero and may be free to grow: the
            // point is the only one when not one of them can.
            std::vector<double> reduced(m_columns, 0.0);
            bool any = false;
            for (size_t column = 0; column < m_columns; ++column) {
                if (!m_removed[column] && !m_inBasis[column]) {
                    reduced[column] = -1.0;
                    any = true;
                }
            }
            if (!any) { return true; }
            size_t entering = 0;
            const End end = minimize(reduced, true, &entering);
            if (end == End::Optimal) { return true; }
            if (end == End::OverLimit) { return !overLimit(); }

            // The step that was to be made: the entering column grows, the basis gives way to it.
            std::vector<double> step(m_open, 0.0);
            step[entering] = 1.0;
            for (size_t row = 0; row < m_program.rows; ++row) {
                const size_t column = static_cast<size_t>(m_basis[row]);
                if (!m_dead[row] && column < m_open) { step[column] = -m_program[row][entering]; }
            }
            size_t moved = m_unknowns;
            for (size_t unknown = 0; unknown < m_unknowns && moved == m_unknowns; ++unknown) {
                const double *cells = m_table[static_cast<size_t>(m_definedBy[unknown])];
                double change = 0.0;
                for (size_t column = 0; column < m_open; ++column) {
                    change -= cells[m_unknowns + column] * step[column];
                }
                if (std::abs(change) > NOTHING) { moved = unknown; }
            }
            if (moved == m_unknowns) { return true; } // nothing of the rectangles moves with it
            const std::optional<double> least = extreme(moved, -1.0);
            const std::optional<double> most = extreme(moved, 1.0);
            if (m_work > m_limits.work) { return ambiguous(moved, "more than one value meets them"); }
            if (least && most) {
                return ambiguous(moved, "anything from " + text(*least) + " to " + text(*most) + " meets them");
            }
            if (least) { return ambiguous(moved, "anything from " + text(*least) + " up meets them"); }
            if (most) { return ambiguous(moved, "anything up to " + text(*most) + " meets them"); }
            return ambiguous(moved, "any value meets them");
        }

        /* ------------------------------ The answer ------------------------------ */

        void write() {
            // What the arithmetic leaves next to a whole number is that number.
            const auto tidy = [](double value) {
                const double whole = std::round(value);
                return (std::abs(value - whole) < NEAR ? whole : value) + 0.0;
            };
            m_solution.diagnostic = LayoutDiagnostic();
            m_solution.rects.resize(m_items.size());
            for (size_t item = 0; item < m_items.size(); ++item) {
                const size_t left = item * UNKNOWNS;
                m_solution.rects[item] = Rect(
                    static_cast<float>(tidy(valueOf(left))),
                    static_cast<float>(tidy(valueOf(left + 1))),
                    static_cast<float>(std::max(0.0, tidy(valueOf(left + 2)))),
                    static_cast<float>(std::max(0.0, tidy(valueOf(left + 3))))
                );
            }
        }

        const std::vector<LayoutKnownRect> &m_known;
        const std::vector<LayoutID> &m_items;
        const std::vector<LayoutConstraint> &m_constraints;
        const LayoutSolverLimits m_limits;
        LayoutSolution m_solution;
        size_t m_work = 0;

        std::unordered_map<LayoutID, size_t> m_itemIndex;
        std::unordered_map<LayoutID, Rect> m_knownRects;
        std::vector<Condition> m_conditions;
        size_t m_unknowns = 0;      // columns of the table: the unknowns,
        size_t m_open = 0;          // then the slacks and the deviations, then the right side
        std::vector<float> m_level; // by open column: the priority its growth costs at; 0 — it costs nothing

        // Every condition as a row; after the elimination a row defines an unknown or is left.
        Matrix m_table;
        std::vector<int> m_definedBy; // by unknown: its row; -1 — no condition says it
        std::vector<char> m_defines;  // by row

        // The rows that are left, over the open columns and the artificial ones after them.
        Matrix m_program;
        size_t m_columns = 0;         // without the right side
        std::vector<size_t> m_source; // by row: its row of the table, which is its condition
        std::vector<int> m_basis;     // by row: its column
        std::vector<char> m_inBasis;  // by column
        std::vector<char> m_removed;  // by column: it stays at zero from now on
        std::vector<char> m_dead;     // by row: it says nothing the others do not
    };

} // namespace

LayoutSolution solveConstraints(
    const std::vector<LayoutKnownRect> &known,
    const std::vector<LayoutID> &items,
    const std::vector<LayoutConstraint> &constraints,
    const LayoutSolverLimits &limits
) {
    return Solver(known, items, constraints, limits).run();
}

} // namespace PandaUI
