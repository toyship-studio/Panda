#pragma once

#include "Foundation/Allocator.hpp"
#include "Foundation/Assert.hpp"

#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace Foundation {

// Commands of any type one after another, read back in the order they were written. There is always room for one
// more: who reads them may be held up for long — a menu that is open keeps the loop of an application for as long
// as the user looks at it, and the events of the mouse go on coming. The memory is a chain of blocks; a block never
// moves, so a command that was read stays where it is until reset().
class CommandBuffer {
    struct Header {
        uint32_t size;
        uint32_t align;
    };

    struct Block {
        uint8_t *data;
        uint32_t size;
        uint32_t used;
    };

public:
    struct Command {
        uint16_t type;

        Command(uint16_t type)
            : type(type) {}

        Command()
            : type(0) {}
    };

    // The size of a block is what usually comes between two resets.
    CommandBuffer(uint32_t blockSize)
        : m_blockSize(blockSize) {
        addBlock(blockSize);
    }

    ~CommandBuffer() {
        for (Block &block : m_blocks) { F_FREE(getAllocator(), block.data); }
    }

    CommandBuffer(const CommandBuffer &) = delete;
    CommandBuffer &operator=(const CommandBuffer &) = delete;

    template<typename CMD>
    void write(CMD &cmd) {
        static_assert(std::is_base_of_v<Command, CMD>, "Not inherited from Command");
        const Header header{sizeof(CMD), alignof(CMD)};
        const uint32_t most = sizeof(Header) + alignof(Header) + sizeof(CMD) + alignof(CMD); // with the gaps
        if (m_blocks.back().used + most > m_blocks.back().size) { addBlock(most > m_blockSize ? most : m_blockSize); }
        Block &block = m_blocks.back();
        std::memcpy(place(block, block.used, sizeof(Header), alignof(Header)), &header, sizeof(Header));
        std::memcpy(place(block, block.used, sizeof(CMD), alignof(CMD)), static_cast<const void *>(&cmd), sizeof(CMD));
    }

    Command *read() {
        if (isEmpty()) { return nullptr; }
        if (m_readPos >= m_blocks[m_readBlock].used) {
            m_readBlock++;
            m_readPos = 0;
        }
        Block &block = m_blocks[m_readBlock];
        Header header;
        std::memcpy(&header, place(block, m_readPos, sizeof(Header), alignof(Header)), sizeof(Header));
        return reinterpret_cast<Command *>(place(block, m_readPos, header.size, header.align));
    }

    // What was read is gone, and so are the blocks a long wait added.
    void reset() {
        while (m_blocks.size() > 1) {
            F_FREE(getAllocator(), m_blocks.back().data);
            m_blocks.pop_back();
        }
        m_blocks.front().used = 0;
        m_readBlock = 0;
        m_readPos = 0;
    }

    bool isEmpty() const {
        return m_readBlock + 1 == m_blocks.size() && m_readPos >= m_blocks.back().used; // nothing that was not read
    }

private:
    void addBlock(uint32_t size) {
        m_blocks.push_back({static_cast<uint8_t *>(F_ALLOC(getAllocator(), size)), size, 0});
    }

    // Where the next `size` bytes of a block lie, from a position that moves past them.
    static uint8_t *place(Block &block, uint32_t &position, uint32_t size, uint32_t align) {
        const uint32_t start = (position + align - 1) & ~(align - 1);
        position = start + size;
        return block.data + start;
    }

    uint32_t m_blockSize;
    std::vector<Block> m_blocks; // the last one is written to
    size_t m_readBlock = 0;
    uint32_t m_readPos = 0;
};

} // namespace Foundation
