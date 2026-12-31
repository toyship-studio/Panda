#pragma once

#include "PandaUI/Layout/LayoutConstraint.hpp"

#include <vector>

// The example the layout by conditions is accepted on: a ticket in an area, with a poster, a
// seat and a button in it, and three rows under it. Seven rectangles are looked for, by 32
// conditions. From one row of the table to the next the width of the area (A), the width the
// ticket would like to have (D) and the priority of "the poster is 120 wide" (P) change.

namespace Ticket {

using namespace PandaUI;

constexpr float AREA_HEIGHT = 680.f;

struct Items {
    LayoutItem area, ticket, poster, seat, book, status, size, priority;

    // What is looked for, in the order the rectangles come back.
    std::vector<LayoutID> wanted() const {
        return {ticket.id, poster.id, seat.id, book.id, status.id, size.id, priority.id};
    }
};

// The conditions, in the order of the task; the two preferences of the width of the poster are
// the 14th and the 15th of them.
inline std::vector<LayoutConstraint> rules(const Items &the, float D, float P, bool withPosterPreferences = true) {
    const LayoutItem &area = the.area, &ticket = the.ticket, &poster = the.poster, &seat = the.seat;
    const LayoutItem &book = the.book, &status = the.status, &size = the.size, &priority = the.priority;
    std::vector<LayoutConstraint> rules = {
        ticket.centerX() == area.centerX(),
        ticket.top() == area.top() + 24.f,
        ticket.width() <= area.width() - 48.f,
        (ticket.width() == D).withPriority(900.f),

        poster.left() == ticket.left() + 12.f,
        poster.top() == ticket.top() + 12.f,
        poster.width() >= 80.f,
        poster.height() == 1.5f * poster.width(),
        seat.left() == poster.right() + 12.f,
        seat.right() == ticket.right() - 12.f,
        seat.top() == poster.top(),
        seat.bottom() == poster.bottom(),
        seat.width() >= 130.f,
    };
    if (withPosterPreferences) {
        rules.push_back((poster.width() == 0.5f * seat.width()).withPriority(750.f));
        rules.push_back((poster.width() == 120.f).withPriority(P));
    }
    const std::vector<LayoutConstraint> rest = {
        book.left() == poster.centerX(),
        book.right() == seat.centerX(),
        book.top() == poster.bottom() + 12.f,
        book.height() == 44.f,
        book.bottom() == ticket.bottom() - 12.f,

        status.top() == ticket.bottom() + 24.f,
        status.left() == ticket.left(),
        status.right() == ticket.right(),
        status.height() == 40.f,
        size.top() == status.bottom() + 16.f,
        size.left() == ticket.left(),
        size.right() == ticket.right(),
        size.height() == 48.f,
        priority.top() == size.bottom() + 12.f,
        priority.left() == ticket.left(),
        priority.right() == ticket.right(),
        priority.height() == 48.f,
    };
    rules.insert(rules.end(), rest.begin(), rest.end());
    return rules;
}

struct Row {
    float A, D, P;
    Rect ticket;             // in the area
    Rect poster, seat, book; // in the ticket

    // A rectangle of the ticket in the coordinates of the area.
    Rect inArea(const Rect &inTicket) const {
        return Rect(
            ticket.origin.x + inTicket.origin.x,
            ticket.origin.y + inTicket.origin.y,
            inTicket.size.width,
            inTicket.size.height
        );
    }
    // The rows under the ticket, in the area: as wide as the ticket; 24, 80 and 140 points under
    // it; 40, 48 and 48 high.
    Rect under(int index) const {
        static const float tops[] = {24.f, 80.f, 140.f}, heights[] = {40.f, 48.f, 48.f};
        return Rect(ticket.origin.x, ticket.maxY() + tops[index], ticket.size.width, heights[index]);
    }
};

inline const Row ROWS[] = {
    {390.f,
     342.f,
     500.f,
     Rect(24.f, 24.f, 342.f, 233.f),
     Rect(12.f, 12.f, 102.f, 153.f),
     Rect(126.f, 12.f, 204.f, 153.f),
     Rect(63.f, 177.f, 165.f, 44.f)},
    {390.f,
     250.f,
     500.f,
     Rect(70.f, 24.f, 250.f, 200.f),
     Rect(12.f, 12.f, 80.f, 120.f),
     Rect(104.f, 12.f, 134.f, 120.f),
     Rect(52.f, 144.f, 119.f, 44.f)},
    {390.f,
     250.f,
     800.f,
     Rect(70.f, 24.f, 250.f, 206.f),
     Rect(12.f, 12.f, 84.f, 126.f),
     Rect(108.f, 12.f, 130.f, 126.f),
     Rect(54.f, 150.f, 119.f, 44.f)},
    {390.f,
     342.f,
     800.f,
     Rect(24.f, 24.f, 342.f, 260.f),
     Rect(12.f, 12.f, 120.f, 180.f),
     Rect(144.f, 12.f, 186.f, 180.f),
     Rect(72.f, 204.f, 165.f, 44.f)},
    {390.f,
     342.f,
     500.f,
     Rect(24.f, 24.f, 342.f, 233.f),
     Rect(12.f, 12.f, 102.f, 153.f),
     Rect(126.f, 12.f, 204.f, 153.f),
     Rect(63.f, 177.f, 165.f, 44.f)},
    {360.f,
     342.f,
     500.f,
     Rect(24.f, 24.f, 312.f, 218.f),
     Rect(12.f, 12.f, 92.f, 138.f),
     Rect(116.f, 12.f, 184.f, 138.f),
     Rect(58.f, 162.f, 150.f, 44.f)},
    {390.f,
     342.f,
     500.f,
     Rect(24.f, 24.f, 342.f, 233.f),
     Rect(12.f, 12.f, 102.f, 153.f),
     Rect(126.f, 12.f, 204.f, 153.f),
     Rect(63.f, 177.f, 165.f, 44.f)},
};

} // namespace Ticket
