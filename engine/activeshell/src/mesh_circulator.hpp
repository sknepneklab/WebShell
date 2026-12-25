#pragma once
#include <array>
#include <iterator>
#include <unordered_set>
#include <vector>

namespace AS
{

    // fwd-decl the mesh
    template <class Property>
    class Mesh;

    namespace detail
    {
        // WebShell: the half-edges around one vertex. Rings are short, so they fit in place and need no memory of their
        // own, and looking through the list is much faster than a set.
        class Ring
        {
        public:
            using value_type = int;
            void push_back(int he)
            {
                if (_size < _few.size())
                    _few[_size] = he;
                else
                {
                    if (_size == _few.size())
                        _many.assign(_few.begin(), _few.end());
                    _many.push_back(he);
                }
                ++_size;
            }
            const int *begin() const { return _size <= _few.size() ? _few.data() : _many.data(); }
            const int *end() const { return begin() + _size; }
            std::size_t size() const { return _size; }
            bool empty() const { return _size == 0; }
            int operator[](std::size_t i) const { return begin()[i]; }
            int at(std::size_t i) const { return begin()[i]; }
            bool contains(int he) const
            {
                for (int other : *this)
                    if (other == he)
                        return true;
                return false;
            }

        private:
            std::array<int, 14> _few;
            std::vector<int> _many;
            std::size_t _size = 0;
        };

        // Collect all half-edges incident to a vertex by walking both
        // directions from a seed half-edge so boundary fans are covered.
        template <class Property>
        inline Ring build_vertex_ring(const Mesh<Property> *mesh, int start_he)
        {
            Ring ring;
            if (!mesh || start_he == invalid_index)
                return ring;

            const auto &hes = mesh->mHalfEdges;

            auto next_ccw = [&](int he)
            {
                int pair = hes[he].pair;
                if (pair == invalid_index)
                    return invalid_index;
                return hes[pair].next;
            };

            auto prev_cw = [&](int he)
            {
                int prev = hes[he].prev;
                if (prev == invalid_index)
                    return invalid_index;
                return hes[prev].pair;
            };

            auto add = [&](int he)
            {
                if (he == invalid_index)
                    return false;
                if (ring.contains(he))
                    return false;
                ring.push_back(he);
                return true;
            };

            if (!add(start_he))
                return ring;

            int he = start_he;
            while (true)
            {
                he = next_ccw(he);
                if (he == invalid_index || he == start_he || !add(he))
                    break;
            }

            he = start_he;
            while (true)
            {
                he = prev_cw(he);
                if (he == invalid_index || he == start_he || !add(he))
                    break;
            }

            return ring;
        }
    } // namespace detail

    /*==========================================================
     * 1.  “vertex → neighbouring vertices”   (counter-clockwise)
     *========================================================*/
    template <class Property>
    class VertexNeighborRange
    {
    public:
        class iterator
        {
            const Mesh<Property> *_mesh{};
            const detail::Ring *_ring{};
            std::size_t _pos{0};

        public:
            // iterator traits
            using value_type = int;
            using reference = int;
            using difference_type = std::ptrdiff_t;
            using pointer = const int *;
            using iterator_category = std::forward_iterator_tag;

            iterator() = default;
            iterator(const Mesh<Property> *mesh, const detail::Ring *ring, std::size_t pos)
                : _mesh(mesh), _ring(ring), _pos(pos) {}

            bool operator==(const iterator &other) const
            {
                return _ring == other._ring && _pos == other._pos;
            }

            bool operator!=(const iterator &other) const
            {
                return !(*this == other);
            }

            int operator*() const // destination vertex
            {
                return _mesh->mHalfEdges[_ring->at(_pos)].to;
            }

            iterator &operator++()
            {
                ++_pos;
                return *this;
            }

            // follow .next around vertex
            iterator &operator++(int)
            {
                iterator tmp = *this;
                ++(*this);
                return tmp;
            }
        };

        VertexNeighborRange(const Mesh<Property> &mesh, int startHE)
            : _mesh{&mesh}, _ring{detail::build_vertex_ring(&mesh, startHE)} {}

        iterator begin() const { return iterator(_mesh, &_ring, 0); }
        iterator end() const { return iterator(_mesh, &_ring, _ring.size()); }

    private:
        const Mesh<Property> *_mesh;
        detail::Ring _ring;
    };

    /*==========================================================
     * 2.  “face → its vertices”  (counter-clockwise along face)
     *========================================================*/
    template <class Property>
    class FaceVertexRange
    {
    public:
        class iterator
        {
            const Mesh<Property> *_mesh{};
            int _start_he{-1};
            int _curr_he{-1};
            bool _done{true};

        public:
            using value_type = int;
            using reference = int;
            using difference_type = std::ptrdiff_t;
            using pointer = const int *;
            using iterator_category = std::forward_iterator_tag;

            iterator() = default;
            iterator(const Mesh<Property> *mesh, int start)
                : _mesh{mesh}, _start_he{start}, _curr_he{start}, _done{start < 0} {}

            bool operator==(const iterator &other) const
            {
                if (_done && other._done)
                    return true;
                return (_curr_he == other._curr_he);
            }

            bool operator!=(const iterator &other) const
            {
                return !(*this == other);
            }

            // int operator*() const
            //{ return _mesh->halfEdgeVertex(_curr_he); }
            int operator*() const { return _curr_he; }

            iterator &operator++() // follow .next around face
            {
                if (_done)
                    return *this;
                int next = _mesh->mHalfEdges[_curr_he].next;
                if (next == _start_he || next == invalid_index)
                {
                    _done = true;
                    _curr_he = invalid_index; // reached the start or invalid
                }
                else
                    _curr_he = next;
                return *this;
            }
        };

        FaceVertexRange(const Mesh<Property> &mesh, int start_he)
            : _mesh{&mesh}, _start_he{start_he} {}

        iterator begin() const { return iterator(_mesh, _start_he); }
        iterator end() const { return iterator(); }

    private:
        const Mesh<Property> *_mesh;
        int _start_he;
    };

    /*==========================================================
     * 3. vertex → incident half-edges (counter-clockwise)
     *==========================================================*/
    template <class Property>
    class VertexHalfEdgeRange
    {
    public:
        class iterator
        {
            const Mesh<Property> *_mesh{};
            const detail::Ring *_ring{};
            std::size_t _pos{0};

        public:
            using value_type = int; // half-edge index
            using reference = int;
            using difference_type = std::ptrdiff_t;
            using pointer = const int *;
            using iterator_category = std::forward_iterator_tag;

            iterator() = default;
            iterator(const Mesh<Property> *mesh, const detail::Ring *ring, std::size_t pos)
                : _mesh(mesh), _ring(ring), _pos(pos) {}

            bool operator==(const iterator &other) const
            {
                return _ring == other._ring && _pos == other._pos;
            }
            bool operator!=(const iterator &other) const { return !(*this == other); }

            // ★ return the current half-edge index (not the neighbor vertex)
            int operator*() const { return _ring->at(_pos); }

            iterator &operator++()
            {
                ++_pos;
                return *this;
            }
            iterator operator++(int)
            {
                iterator tmp = *this;
                ++(*this);
                return tmp;
            }
        };

        VertexHalfEdgeRange(const Mesh<Property> &mesh, int startHE)
            : _mesh{&mesh}, _ring{detail::build_vertex_ring(&mesh, startHE)} {}

        iterator begin() const { return iterator(_mesh, &_ring, 0); }
        iterator end() const { return iterator(_mesh, &_ring, _ring.size()); }

    private:
        const Mesh<Property> *_mesh;
        detail::Ring _ring;
    };

} // namespace AS
