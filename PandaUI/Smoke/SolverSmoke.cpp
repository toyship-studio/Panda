#include "Check.hpp"
#include "Ticket.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// The solver of the layout by conditions, called directly (solveConstraints). This program is
// built of this file and of the source of the solver, with the headers of PandaUI: no view, no
// window, no renderer and no library of a platform is in it.

using namespace PandaUI;

namespace {

const Ticket::Items THE = {1, 2, 3, 4, 5, 6, 7, 8};

LayoutSolution
solve(float A, const std::vector<LayoutConstraint> &rules, const LayoutSolverLimits &limits = LayoutSolverLimits()) {
    return solveConstraints({{THE.area.id, Rect(0.f, 0.f, A, Ticket::AREA_HEIGHT)}}, THE.wanted(), rules, limits);
}

void checkRow(const LayoutSolution &solution, const Ticket::Row &row) {
    CHECK(solution.diagnostic.isOk());
    CHECK(solution.rects.size() == 7);
    if (solution.rects.size() != 7) { return; }
    CHECK_RECT(solution.rects[0], row.ticket);
    CHECK_RECT(solution.rects[1], row.inArea(row.poster));
    CHECK_RECT(solution.rects[2], row.inArea(row.seat));
    CHECK_RECT(solution.rects[3], row.inArea(row.book));
    CHECK_RECT(solution.rects[4], row.under(0));
    CHECK_RECT(solution.rects[5], row.under(1));
    CHECK_RECT(solution.rects[6], row.under(2));
}

// A call that failed leaves nothing behind: the first row comes out as it did.
void checkFirstRowComes() {
    const Ticket::Row &row = Ticket::ROWS[0];
    checkRow(solve(row.A, Ticket::rules(THE, row.D, row.P)), row);
}

// It says why, and gives no rectangle.
void checkFails(const LayoutSolution &solution, LayoutStatus status) {
    CHECK(solution.diagnostic.status == status);
    CHECK(solution.rects.empty());
    CHECK(!solution.diagnostic.message.empty());
    std::printf("    %s\n", solution.diagnostic.message.c_str());
}

// One rectangle in a box of 300 by 200.
const LayoutItem BOX(1), A(2), B(3), C(4);

LayoutSolution solveIn(const std::vector<LayoutID> &items, const std::vector<LayoutConstraint> &rules) {
    return solveConstraints({{BOX.id, Rect(0.f, 0.f, 300.f, 200.f)}}, items, rules);
}

// The conditions that put `item` at the corner of the box, 10 high: its width is left to say.
std::vector<LayoutConstraint> atTheCorner(const LayoutItem &item) {
    return {item.left() == BOX.left(), item.top() == BOX.top(), item.height() == 10.f};
}

float widthOfA(std::vector<LayoutConstraint> rules) {
    const std::vector<LayoutConstraint> place = atTheCorner(A);
    rules.insert(rules.end(), place.begin(), place.end());
    const LayoutSolution solution = solveIn({A.id}, rules);
    CHECK(solution.diagnostic.isOk());
    return solution.rects.empty() ? -1.f : solution.rects[0].size.width;
}

/* ------------------------------ The table of the task ------------------------------ */

void theSevenRows() {
    for (const Ticket::Row &row : Ticket::ROWS) {
        const LayoutSolution solution = solve(row.A, Ticket::rules(THE, row.D, row.P));
        checkRow(solution, row);
        if (solution.rects.size() != 7) { continue; }
        const Rect ticket = solution.rects[0];
        const auto inTicket = [&](size_t index) {
            Rect rect = solution.rects[index];
            rect.origin.x -= ticket.origin.x;
            rect.origin.y -= ticket.origin.y;
            return rect;
        };
        const Rect poster = inTicket(1), seat = inTicket(2), book = inTicket(3);
        std::printf(
            "    A %g  D %g  P %g   ticket %g, %g, %g, %g   poster %g, %g, %g, %g   seat %g, %g, %g, %g   "
            "book %g, %g, %g, %g\n",
            row.A,
            row.D,
            row.P,
            ticket.origin.x,
            ticket.origin.y,
            ticket.size.width,
            ticket.size.height,
            poster.origin.x,
            poster.origin.y,
            poster.size.width,
            poster.size.height,
            seat.origin.x,
            seat.origin.y,
            seat.size.width,
            seat.size.height,
            book.origin.x,
            book.origin.y,
            book.size.width,
            book.size.height
        );
    }
    // The button of the first row in the coordinates of the area.
    const LayoutSolution first = solve(390.f, Ticket::rules(THE, 342.f, 500.f));
    if (first.rects.size() == 7) { CHECK_RECT(first.rects[3], 87.f, 201.f, 165.f, 44.f); }
}

/* ------------------------------ What it says instead of rectangles ------------------------------ */

void requiredConditionsThatCannotHoldTogether() {
    // An area of 290 leaves the ticket 242 at most, and the poster with the seat need 246.
    const LayoutSolution narrow = solve(290.f, Ticket::rules(THE, 342.f, 500.f));
    checkFails(narrow, LayoutStatus::Conflict);
    CHECK(narrow.diagnostic.constraint >= 0 && narrow.diagnostic.constraint < 32);
    checkFirstRowComes();

    // Two that say different things of one width; a size below zero; a condition between what is
    // known alone, which nothing that is looked for can make hold.
    std::vector<LayoutConstraint> rules = atTheCorner(A);
    rules.push_back(A.width() == 10.f);
    rules.push_back(A.width() == 20.f);
    const LayoutSolution twice = solveIn({A.id}, rules);
    checkFails(twice, LayoutStatus::Conflict);
    CHECK(twice.diagnostic.item == A.id);

    rules = atTheCorner(A);
    rules.push_back(A.right() == A.left() - 5.f);
    checkFails(solveIn({A.id}, rules), LayoutStatus::Conflict);

    rules = atTheCorner(A);
    rules.push_back(A.width() == 10.f);
    rules.push_back(BOX.width() == 100.f);
    const LayoutSolution known = solveIn({A.id}, rules);
    checkFails(known, LayoutStatus::Conflict);
    CHECK(known.diagnostic.constraint == 4);
    checkFirstRowComes();
}

void conditionsThatLeaveAChoice() {
    // The first row without the two preferences of the width of the poster.
    const std::vector<LayoutConstraint> rules = Ticket::rules(THE, 342.f, 500.f, false);
    checkFails(solve(390.f, rules), LayoutStatus::Ambiguous);
    // What they leave open is that width, from 80 to 176: a preference of the lowest priority
    // each way finds the two ends.
    std::vector<LayoutConstraint> narrow = rules, wide = rules;
    narrow.push_back((THE.poster.width() == 0.f).withPriority(1.f));
    wide.push_back((THE.poster.width() == 1000.f).withPriority(1.f));
    const LayoutSolution least = solve(390.f, narrow), most = solve(390.f, wide);
    CHECK(least.diagnostic.isOk() && most.diagnostic.isOk());
    if (least.rects.size() == 7 && most.rects.size() == 7) {
        CHECK_NUMBER(least.rects[1].size.width, 80.f);
        CHECK_NUMBER(most.rects[1].size.width, 176.f);
    }
    checkFirstRowComes();

    // A rectangle no condition names, and one that has a size and no place.
    const LayoutSolution unnamed = solveIn({A.id}, {});
    checkFails(unnamed, LayoutStatus::Ambiguous);
    CHECK(unnamed.diagnostic.item == A.id);
    checkFails(solveIn({A.id}, {A.width() == 10.f, A.height() == 10.f}), LayoutStatus::Ambiguous);
    checkFirstRowComes();
}

void whatCannotBeAsked() {
    const float notANumber = std::numeric_limits<float>::quiet_NaN();
    const float endless = std::numeric_limits<float>::infinity();
    const std::vector<LayoutConstraint> good = Ticket::rules(THE, 342.f, 500.f);
    const std::vector<LayoutKnownRect> area = {{THE.area.id, Rect(0.f, 0.f, 390.f, Ticket::AREA_HEIGHT)}};
    const auto with = [&good](const LayoutConstraint &one) {
        std::vector<LayoutConstraint> rules = good;
        rules.push_back(one);
        return rules;
    };

    // An ID nobody has: neither looked for nor known.
    const LayoutItem nobody(99);
    const LayoutSolution unknown = solve(390.f, with(THE.book.left() == nobody.right()));
    checkFails(unknown, LayoutStatus::InvalidInput);
    CHECK(unknown.diagnostic.item == nobody.id && unknown.diagnostic.constraint == 32);
    checkFirstRowComes();

    // What is not a number: in a condition, in a known rectangle.
    checkFails(solve(390.f, with(THE.book.height() == notANumber)), LayoutStatus::InvalidInput);
    checkFails(solve(390.f, with(THE.book.height() == endless * THE.seat.height())), LayoutStatus::InvalidInput);
    checkFails(solve(390.f, with((THE.book.height() == 44.f).withPriority(notANumber))), LayoutStatus::InvalidInput);
    checkFails(solve(notANumber, good), LayoutStatus::InvalidInput);
    checkFails(solve(endless, good), LayoutStatus::InvalidInput);
    checkFirstRowComes();

    // A priority out of its range, a size of a known rectangle below zero, no item at all.
    checkFails(solve(390.f, with((THE.book.height() == 44.f).withPriority(0.f))), LayoutStatus::InvalidInput);
    checkFails(solve(390.f, with((THE.book.height() == 44.f).withPriority(1001.f))), LayoutStatus::InvalidInput);
    checkFails(solve(-390.f, good), LayoutStatus::InvalidInput);
    checkFails(solve(390.f, with(LayoutItem().width() == 44.f)), LayoutStatus::InvalidInput);

    // An attribute and a relation there are none of.
    LayoutConstraint odd = THE.book.height() == 44.f;
    odd.first.attribute = static_cast<LayoutAttribute>(42);
    checkFails(solve(390.f, with(odd)), LayoutStatus::InvalidInput);
    odd = THE.book.height() == 44.f;
    odd.relation = static_cast<LayoutRelation>(42);
    checkFails(solve(390.f, with(odd)), LayoutStatus::InvalidInput);

    // An ID that names nothing or is given twice: among those looked for, among the known ones,
    // in both.
    std::vector<LayoutID> items = THE.wanted();
    items.push_back(0);
    checkFails(solveConstraints(area, items, good), LayoutStatus::InvalidInput);
    items = THE.wanted();
    items.push_back(THE.seat.id);
    checkFails(solveConstraints(area, items, good), LayoutStatus::InvalidInput);
    items = THE.wanted();
    items.push_back(THE.area.id);
    checkFails(solveConstraints(area, items, good), LayoutStatus::InvalidInput);
    checkFails(solveConstraints({area[0], area[0]}, THE.wanted(), good), LayoutStatus::InvalidInput);
    checkFails(solveConstraints({{0, Rect()}}, THE.wanted(), good), LayoutStatus::InvalidInput);
    checkFirstRowComes();
}

void moreThanIsAllowed() {
    const std::vector<LayoutConstraint> rules = Ticket::rules(THE, 342.f, 500.f);
    LayoutSolverLimits limits;
    limits.work = 100;
    checkFails(solve(390.f, rules, limits), LayoutStatus::LimitExceeded);
    checkFirstRowComes();
    limits = LayoutSolverLimits();
    limits.memory = 1000;
    checkFails(solve(390.f, rules, limits), LayoutStatus::LimitExceeded);
    checkFirstRowComes();
}

/* ------------------------------ The preferences ------------------------------ */

void aStrongerPreferenceAgainstManyWeaker() {
    // One preference of 500 against forty of 499: a sum of weights would give in to them.
    std::vector<LayoutConstraint> rules = {(A.width() == 100.f).withPriority(500.f)};
    for (int count = 0; count < 40; ++count) { rules.push_back((A.width() == 0.f).withPriority(499.f)); }
    CHECK_NUMBER(widthOfA(rules), 100.f);
    // A required condition against all of them.
    rules.push_back(A.width() <= 60.f);
    CHECK_NUMBER(widthOfA(rules), 60.f);

    // A weaker one chooses among what the stronger ones leave equal, and comes as near to its
    // own as they let it.
    CHECK_NUMBER(widthOfA({(A.width() >= 50.f).withPriority(600.f), (A.width() == 20.f).withPriority(300.f)}), 50.f);
    CHECK_NUMBER(widthOfA({(A.width() <= 80.f).withPriority(600.f), (A.width() == 200.f).withPriority(300.f)}), 80.f);
    CHECK_NUMBER(widthOfA({(A.width() >= 50.f).withPriority(600.f), (A.width() == 70.f).withPriority(300.f)}), 70.f);
    // No size goes below zero for a preference.
    CHECK_NUMBER(widthOfA({(A.width() == -50.f).withPriority(500.f)}), 0.f);
}

void onePriorityHasOneResult() {
    // The same conditions in another order come to the same rectangles.
    const Ticket::Row &row = Ticket::ROWS[1];
    std::vector<LayoutConstraint> rules = Ticket::rules(THE, row.D, row.P);
    std::reverse(rules.begin(), rules.end());
    checkRow(solve(row.A, rules), row);
    std::rotate(rules.begin(), rules.begin() + 11, rules.end());
    checkRow(solve(row.A, rules), row);

    // Three of one priority: the least they can miss by together is at the middle one.
    const auto wants = [](float width) { return (A.width() == width).withPriority(500.f); };
    CHECK_NUMBER(widthOfA({wants(100.f), wants(200.f), wants(150.f)}), 150.f);
    CHECK_NUMBER(widthOfA({wants(150.f), wants(200.f), wants(100.f)}), 150.f);
    // Two that agree are one.
    CHECK_NUMBER(widthOfA({wants(120.f), wants(120.f)}), 120.f);

    // Two that pull apart miss by as much anywhere between them: nothing is chosen for them,
    // whichever comes first.
    for (const bool swapped : {false, true}) {
        std::vector<LayoutConstraint> apart = atTheCorner(A);
        apart.push_back(wants(swapped ? 200.f : 100.f));
        apart.push_back(wants(swapped ? 100.f : 200.f));
        checkFails(solveIn({A.id}, apart), LayoutStatus::Ambiguous);
    }
}

/* ------------------------------ The conditions ------------------------------ */

void chainsAndTheTwoDirections() {
    // Two widths, each said through the other: one answer.
    std::vector<LayoutConstraint> rules = {
        A.width() == 0.5f * B.width() + 30.f,
        B.width() == 0.5f * A.width() + 30.f,
        A.left() == BOX.left() + 10.f,
        A.top() == BOX.top(),
        // One direction through the other.
        A.height() == 0.5f * A.width(),
        B.top() == A.right(),
        B.height() == A.width(),
        // The middles.
        B.centerX() == BOX.centerX(),
        C.centerX() == A.centerX(),
        C.centerY() == BOX.centerY(),
        C.width() <= 0.25f * BOX.width(),
        C.width() >= 75.f,
        C.bottom() == BOX.bottom() - 20.f,
    };
    const LayoutSolution solution = solveIn({A.id, B.id, C.id}, rules);
    CHECK(solution.diagnostic.isOk());
    if (solution.rects.size() == 3) {
        CHECK_RECT(solution.rects[0], 10.f, 0.f, 60.f, 30.f);
        CHECK_RECT(solution.rects[1], 120.f, 70.f, 60.f, 60.f);
        CHECK_RECT(solution.rects[2], 2.5f, 20.f, 75.f, 160.f);
    }

    // A chain that says the same thing twice leaves a choice; one that denies itself cannot hold.
    rules = atTheCorner(A);
    const std::vector<LayoutConstraint> placeB = {B.left() == A.right(), B.top() == BOX.top(), B.height() == 10.f};
    rules.insert(rules.end(), placeB.begin(), placeB.end());
    std::vector<LayoutConstraint> same = rules, denied = rules;
    same.push_back(A.width() == 2.f * B.width() - 10.f);
    same.push_back(B.width() == 0.5f * A.width() + 5.f);
    checkFails(solveIn({A.id, B.id}, same), LayoutStatus::Ambiguous);
    denied.push_back(A.width() == B.width() + 10.f);
    denied.push_back(B.width() == A.width() + 10.f);
    checkFails(solveIn({A.id, B.id}, denied), LayoutStatus::Conflict);
}

void partsOfAPoint() {
    // Three columns of one width across 100 points: a third each, not brought to whole points.
    const std::vector<LayoutConstraint> rules = {
        A.left() == BOX.left(),
        B.left() == A.right(),
        C.left() == B.right(),
        C.right() == BOX.left() + 100.f,
        A.width() == B.width(),
        B.width() == C.width(),
        A.top() == BOX.top(),
        B.top() == BOX.top(),
        C.top() == BOX.top(),
        A.height() == 10.5f,
        B.height() == A.height(),
        C.height() == 0.25f * A.height(),
    };
    const LayoutSolution solution = solveIn({A.id, B.id, C.id}, rules);
    CHECK(solution.diagnostic.isOk());
    if (solution.rects.size() != 3) { return; }
    const float third = 100.f / 3.f;
    CHECK(std::abs(solution.rects[0].size.width - third) < 1e-4f);
    CHECK(std::abs(solution.rects[1].origin.x - third) < 1e-4f);
    CHECK(std::abs(solution.rects[2].origin.x - 2.f * third) < 1e-4f);
    CHECK(solution.rects[0].size.height == 10.5f && solution.rects[2].size.height == 2.625f);
    // What the arithmetic leaves next to nothing is nothing.
    CHECK(solution.rects[0].origin.x == 0.f && solution.rects[0].origin.y == 0.f);
    CHECK_NUMBER(widthOfA({A.width() == 0.1f * BOX.width()}), 30.f);
}

} // namespace

int main() {
    return Smoke::run(
        "PandaUI solver smoke",
        {
            {"the seven rows of the ticket", theSevenRows},
            {"required conditions that cannot hold together", requiredConditionsThatCannotHoldTogether},
            {"conditions that leave a choice", conditionsThatLeaveAChoice},
            {"what cannot be asked", whatCannotBeAsked},
            {"more than is allowed", moreThanIsAllowed},
            {"a stronger preference against many weaker", aStrongerPreferenceAgainstManyWeaker},
            {"one priority has one result", onePriorityHasOneResult},
            {"chains and the two directions", chainsAndTheTwoDirections},
            {"parts of a point", partsOfAPoint},
        }
    );
}
