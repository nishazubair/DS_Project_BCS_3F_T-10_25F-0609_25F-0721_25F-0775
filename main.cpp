#define _CRT_SECURE_NO_WARNINGS
#include <iostream>
#include <fstream>
#include <string>
#include <cstdlib>
#include <ctime>
using namespace std;

const int HASH_SIZE = 101;   // prime table size for the hash table
const int MAX_V = 20;        // max sectors (vertices) in the airspace graph

// index = priorityLevel (1 = most urgent ... 9 = routine)
const char* const PRIO_NAME[10] = { "", "WAR", "HIJACK", "CYBER", "MISSING", "FUEL", "MEDICAL", "WEATHER", "MECHANICAL", "NORMAL" };

// own random generator (linear congruential), seeded through seedValue
static unsigned long seedValue = 7;
inline int rnd(int n) {
    if (n <= 0) return 0;
    seedValue = seedValue * 1103515245UL + 12345UL;
    return (int)((seedValue >> 16) % n);
}

// files use '_' instead of spaces ("Control_Tower"); turn them back into spaces
inline string fixName(string s) {
    for (int i = 0; i < (int)s.size(); i++)
        if (s[i] == '_')
            s[i] = ' ';
    return s;
}

// converts lowercase letters to uppercase
inline string upper(string s) {
    for (int i = 0; i < (int)s.size(); i++)
        if (s[i] >= 'a' && s[i] <= 'z')
            s[i] -= 32;
    return s;
}

// reads one word from the keyboard (exits cleanly if the input ends)
inline string readWord() {
    string w;
    if (!(cin >> w))
        exit(0);
    return w;
}

// reads a non-negative number; returns -1 if the user typed anything else
inline int readInt() {
    string w = readWord();
    if (w.size() > 6) return -1;

    for (int i = 0; i < (int)w.size(); i++)
        if (w[i] < '0' || w[i] > '9')
            return -1;

    return atoi(w.c_str());
}

// prints a text file, skipping the first 'skip' lines
inline bool printFile(const string& fn, int skip = 0) {
    ifstream in(fn.c_str());
    if (!in) { cout << "[ATC Error] Cannot open " << fn << endl; return false; }
    string line; int i = 0;
    while (getline(in, line)) { if (i++ >= skip) cout << line << endl; }
    return true;
}

// escalation window (in ticks) for each priority
inline int windowFor(int p, const string& threat = "") {
    if (p == 1) return 2;                  // war
    if (p == 2) return threat == "Overflow Jet" ? 3 : 2;   // hijack: each hijacker group has its own window
    if (p == 5 || p == 8) return 5;        // fuel, mechanical
    if (p == 6 || p == 7) return 4;        // medical, weather
    return 8;                              // normal
}

struct Flight {
    string callsign, type, airline, origin, dest, threat, sector, runway;
    int pax, fuel, arrivalTick, priority, window, wait;   // wait = ticks left on the current corridor
    bool cleared, handled;                                // cleared for landing / emergency handled
    int route[MAX_V]; int routeLen, routePos;             // planned route (sector indices), routePos = current position
    Flight* next;                                         // next node of the linked flight list
    Flight() {
        pax = fuel = arrivalTick = wait = 0; priority = 9; window = windowFor(9);
        cleared = handled = false; routeLen = routePos = 0; next = nullptr;
    }
};

struct Crew { string id, name, role, callsign; Crew* next; };

// singly linked queue: head = front, tail = back
template <class T> class Queue {
    struct N { T v; N* next; };
    N* h, * t; int cnt;
public:
    Queue() {
        h = t = nullptr;
        cnt = 0;
    }

    ~Queue() { while (h) pop(); }

    void push(T v) {
        N* n = new N{ v, nullptr };
        if (t)
            t->next = n;
        else
            h = n;
        t = n;
        cnt++;
    }

    T pop() {
        N* n = h;
        T v = n->v;
        h = n->next;
        if (!h)
            t = nullptr;
        delete n;
        cnt--;
        return v;
    }

    T front() { return h->v; }
    bool empty() { return h == nullptr; }
    int size() { return cnt; }
    T at(int i) {      // i-th element (for display)
        N* c = h;
        while (i-- > 0)
            c = c->next;
        return c->v;
    }

    void remove(T v) {      // remove the first matching value
        N* p = nullptr, * c = h;
        while (c && !(c->v == v)) { p = c; c = c->next; }
        if (!c) return;
        if (p) p->next = c->next; else h = c->next;
        if (c == t) t = p;
        delete c; cnt--;
    }
};

// singly linked stack: top = newest
template <class T> class Stack {
    struct N { T v; N* next; };
    N* top;
public:
    Stack() { top = nullptr; }
    ~Stack() { clear(); }
    void push(T v) { top = new N{ v, top }; }
    T pop() { N* n = top; T v = n->v; top = n->next; delete n; return v; }
    bool empty() { return top == nullptr; }
    void clear() { while (top) pop(); }
};

// min-heap in a dynamic array: the smallest key is always at index 0
// a[] holds the values, k[] the keys; both arrays are swapped together
template <class T> class Heap {
    T* a; long* k; int n, cap;
    void swp(int i, int j) { T t = a[i]; a[i] = a[j]; a[j] = t; long q = k[i]; k[i] = k[j]; k[j] = q; }
    void up(int i) { while (i > 0 && k[(i - 1) / 2] > k[i]) { swp(i, (i - 1) / 2); i = (i - 1) / 2; } }
    void down(int i) {
        while (true) {
            int l = 2 * i + 1, r = l + 1, m = i;
            if (l < n && k[l] < k[m]) m = l;
            if (r < n && k[r] < k[m]) m = r;
            if (m == i) break;
            swp(i, m); i = m;
        }
    }
public:
    Heap() { cap = 64; n = 0; a = new T[cap]; k = new long[cap]; }
    ~Heap() { delete[] a; delete[] k; }
    void push(long key, T v) {
        if (n == cap) {     // array full: double its size
            cap *= 2; T* na = new T[cap]; long* nk = new long[cap];
            for (int i = 0; i < n; i++) { na[i] = a[i]; nk[i] = k[i]; }
            delete[] a; delete[] k; a = na; k = nk;
        }
        a[n] = v; k[n] = key; up(n); n++;
    }
    T pop() { T r = a[0]; n--; a[0] = a[n]; k[0] = k[n]; down(0); return r; }
    T top() { return a[0]; }
    bool empty() { return n == 0; }
    int size() { return n; }
    T at(int i) { return a[i]; }
    void remove(T v) {      // remove an arbitrary value, then repair the heap
        for (int i = 0; i < n; i++) if (a[i] == v) {
            n--;
            if (i != n) { a[i] = a[n]; k[i] = k[n]; up(i); down(i); }
            return;
        }
    }
};

class Registration {
    Crew* chead, * ctail;               // crew list (singly linked)
    Flight* table[HASH_SIZE];          // hash table slots (pointers to list nodes)
    int state[HASH_SIZE];              // slot state: 0 empty, 1 used, 2 tombstone (deleted)
    int collisions, longest;           // statistics for displayStats

    // polynomial string hash reduced modulo the (prime) table size
    int hashFn(const string& s) {
        int h = 0;
        for (int i = 0; i < (int)s.size(); i++)
            h = (h * 31 + (unsigned char)s[i]) % HASH_SIZE;
        return h;
    }

    // probe linearly until the callsign is found or an EMPTY slot is hit
    // tombstones are skipped so earlier collisions stay reachable
    int slot(const string& cs) {
        int i = hashFn(cs), p = 0;
        while (state[i] != 0 && p < HASH_SIZE) {
            if (state[i] == 1 && table[i]->callsign == cs) return i;
            i = (i + 1) % HASH_SIZE;
            p++;
        }
        return -1;
    }
public:
    Flight* head, * tail; int count;    // list of active flights

    Registration() {
        head = tail = nullptr;
        chead = ctail = nullptr;
        count = collisions = longest = 0;
        for (int i = 0; i < HASH_SIZE; i++) { table[i] = nullptr; state[i] = 0; }
    }

    ~Registration() {
        while (head) { Flight* n = head->next; delete head; head = n; }
        while (chead) { Crew* n = chead->next; delete chead; chead = n; }
    }

    // O(1) average lookup through the hash table
    Flight* find(const string& cs) {
        int i = slot(cs);
        return i < 0 ? nullptr : table[i];
    }

    // append at the tail of the list and insert into the hash table
    // false for a duplicate callsign or a nearly full table
    bool addFlight(Flight* f) {
        if (count >= HASH_SIZE - 5 || find(f->callsign)) return false;
        f->next = nullptr;
        if (tail) tail->next = f; else head = f;
        tail = f;
        count++;

        int i = hashFn(f->callsign), p = 0;
        while (state[i] == 1) {         // linear probing: try the next slot
            i = (i + 1) % HASH_SIZE;
            p++;
            collisions++;
        }
        table[i] = f;
        state[i] = 1;
        if (p > longest) longest = p;
        return true;
    }

    // leave a tombstone in the hash table, unlink the node and free it
    bool removeFlight(const string& cs) {
        int i = slot(cs);
        if (i < 0) return false;
        Flight* f = table[i];
        state[i] = 2;

        Flight* p = nullptr, * c = head;
        while (c != f) { p = c; c = c->next; }
        if (p) p->next = f->next; else head = f->next;
        if (tail == f) tail = p;
        delete f;
        count--;
        return true;
    }

    // every active flight burns 1 unit of fuel per tick
    void updateAllFlights() { for (Flight* f = head; f; f = f->next) f->fuel--; }

    void printFlight(Flight* f) {
        cout << f->callsign << " | " << f->type << " | " << f->airline << " | " << f->origin << "->" << f->dest << " | pax " << f->pax
            << " | fuel " << f->fuel << " | " << f->sector << " -> " << f->runway << " | " << PRIO_NAME[f->priority] << endl;
    }

    void displayAllFlights() {
        cout << "--- Flight Records (" << count << ") ---" << endl;
        for (Flight* f = head; f; f = f->next) printFlight(f);
    }

    // crew records are appended at the tail of their own list
    void addCrew(Crew* c) {
        c->next = nullptr;
        if (ctail) ctail->next = c; else chead = c;
        ctail = c;
    }

    void displayAllCrew() {
        cout << "--- Crew Members ---" << endl;
        for (Crew* c = chead; c; c = c->next)
            cout << c->id << " | " << c->name << " | " << c->role << " | " << c->callsign << endl;
    }

    // name of the pilot assigned to a callsign
    string pilotOf(const string& cs) {
        for (Crew* c = chead; c; c = c->next)
            if (c->callsign == cs && c->role == "Pilot")
                return c->name;
        return "unknown";
    }

    void displayStats() {
        cout << "Hash table: load factor " << (double)count / HASH_SIZE
            << ", collisions " << collisions << ", longest probe " << longest << endl;
    }
};

class EmergencyLanding {
    Queue<Flight*> q;      // routine flights (priority 9), first come first served
    Heap<Flight*> hp;      // emergencies (priority 1..8), most urgent first
public:
    void enqueueNormal(Flight* f) { q.push(f); }
    Flight* dequeueNormal() { return q.pop(); }
    Flight* frontNormal() { return q.front(); }
    bool isEmptyNormal() { return q.empty(); }

    // heap key combines both fields: key = priority * 1000 + arrivalTick
    // a smaller priority number wins, and on a tie the earlier arrival wins
    void insertEmergency(Flight* f) { hp.push(f->priority * 1000L + f->arrivalTick, f); }
    Flight* extractMin() { return hp.pop(); }
    Flight* peekMin() { return hp.top(); }
    bool isEmptyHeap() { return hp.empty(); }

    // a flight leaves both structures (landed, crashed, cleared or re-prioritised)
    void remove(Flight* f) {
        q.remove(f);
        hp.remove(f);
    }

    void displayNormalQueue() {
        cout << "Normal landing queue (" << q.size() << "):" << endl;
        for (int i = 0; i < q.size(); i++)
            cout << "  " << i + 1 << ". " << q.at(i)->callsign << " -> " << q.at(i)->runway << endl;
    }

    void displayHeap() {
        cout << "Emergency heap (" << hp.size() << "), index 0 is dispatched next:" << endl;
        for (int i = 0; i < hp.size(); i++)
            cout << "  [" << i << "] " << hp.at(i)->callsign << " " << PRIO_NAME[hp.at(i)->priority]
            << " (arrived tick " << hp.at(i)->arrivalTick << ")" << endl;
    }
};

// saved state of one flight (kind 0) or one cyber alert (kind 1)
// chain = how many extra snapshots below this one on the stack belong to the same command
struct Snap {
    int kind, alertIdx, priority, window, arrival, delta, chain;
    string callsign, runway, sector;
    bool cleared, handled, cut;
};

class CommandHistory {
    struct L { string text; L* prev, * next; };      // doubly linked log node
    L* head, * tail;
    Stack<Snap> undoS, redoS;
public:
    CommandHistory() { head = tail = nullptr; }

    ~CommandHistory() {
        while (head) { L* n = head->next; delete head; head = n; }
    }

    // append one line to the log at the tail
    void logCommand(const string& action, const string& callsign, int tick) {
        L* n = new L{ "Tick " + to_string(tick) + ": " + action + " " + callsign, tail, nullptr };
        if (tail) tail->next = n; else head = n;
        tail = n;
    }

    void pushSnapshot(Snap s) { undoS.push(s); redoS.clear(); }   // a new command invalidates redo
    void pushUndoOnly(Snap s) { undoS.push(s); }                  // used by redo and grouped commands
    void pushRedoOnly(Snap s) { redoS.push(s); }                  // used by undo

    // pop the newest snapshot; false when the stack is empty
    bool undo(Snap& out) {
        if (undoS.empty()) return false;
        out = undoS.pop();
        return true;
    }

    bool redo(Snap& out) {
        if (redoS.empty()) return false;
        out = redoS.pop();
        return true;
    }

    // walk the list backwards from the tail
    void displayHistory(int count) {
        cout << "Last commands (newest first):" << endl;
        int i = 0;
        for (L* c = tail; c && i < count; c = c->prev, i++)
            cout << "  " << c->text << endl;
    }

    void displayLastCommand() {
        if (tail) cout << "Last command: " << tail->text << endl;
    }
};

//  MODULE 4 : BSTflight (Binary Search Tree for the flight manifest)
//  What it does: keeps all active flights sorted by callsign (BB-211,
//  BB-437, ...) so we can search, insert and delete a flight quickly.
//  Rule of the tree: smaller callsign goes LEFT, bigger goes RIGHT.
//  Note: the tree only stores a pointer to the Flight, it does not own
//  the Flight itself (Registration owns it).

// One box in the tree.
// f = the flight stored here, l = left child, r = right child,
// h = height of this node (a leaf has height 1)
struct TNode { Flight* f; TNode* l, * r; int h; };

class BSTflight {
protected:   // protected so the AVL class (Module 5) can use these later
    TNode* root;   // top of the tree (nullptr when the tree is empty)

    // Height of a node. An empty node (nullptr) has height 0.
    static int ht(TNode* n) { return n ? n->h : 0; }

    // Recalculate a node's height = 1 + the taller of its two children.
    static void upd(TNode* n) {
        int a = ht(n->l);
        int b = ht(n->r);
        n->h = 1 + (a > b ? a : b);
    }

    // Called after every insert/delete on the way back up.
    // Plain BST: only refresh the height.
    // "virtual" lets AVL replace this with a version that also balances.
    virtual TNode* fix(TNode* n) {
        upd(n);
        return n;
    }      // BST: only refresh the height

    // Insert a flight (recursive). Returns the new root of this subtree.
    TNode* ins(TNode* n, Flight* f) {
        // Empty spot found: create the new node here (height 1)
        if (!n)
            return new TNode{ f, nullptr, nullptr, 1 };
        // Smaller callsign goes left, otherwise right
        if (f->callsign < n->f->callsign)
            n->l = ins(n->l, f);
        else
            n->r = ins(n->r, f);

        return fix(n);   // update height while coming back up
    }

    // Delete the flight with callsign 'cs' (recursive).
    // Returns the new root of this subtree.
    // Delete the flight with callsign 'cs' (recursive).
// Returns the new root of this subtree.
    TNode* del(TNode* n, const string& cs) {

        // CASE 0: tree/subtree is empty -> callsign not found, nothing to delete
        if (!n)
            return nullptr;

        // Not this node yet: keep searching
        if (cs < n->f->callsign) {
            n->l = del(n->l, cs);          // search in the left side
        }
        else if (cs > n->f->callsign) {
            n->r = del(n->r, cs);          // search in the right side
        }
        else {
            // ---- Found the node to delete ----

            // CASE 1: leaf node (no children)
            // Just delete it. Its parent will now point to nullptr.
            if (!n->l && !n->r) {
                delete n;
                return nullptr;
            }

            // CASE 2: only a RIGHT child (left is empty)
            // Delete the node and put its right child in its place.
            else if (!n->l) {
                TNode* c = n->r;
                delete n;
                return c;
            }

            // CASE 3: only a LEFT child (right is empty)
            // Delete the node and put its left child in its place.
            else if (!n->r) {
                TNode* c = n->l;
                delete n;
                return c;
            }

            // CASE 4: two children
            // Find the in-order successor = smallest node in the right subtree.
            // Copy its flight into this node, then delete the successor
            // from the right subtree (it has at most one child, so it falls
            // into case 1 or 2 on the recursive call).
            else {
                TNode* m = n->r;
                while (m->l)
                    m = m->l;
                n->f = m->f;
                n->r = del(n->r, m->f->callsign);
            }
        }

        return fix(n);   // update height (and balance in AVL) while coming back up
    }

    // In-order traversal (left, node, right) = prints flights in
    // sorted callsign order.
    void inorder(TNode* n) {
        if (!n) return;
        inorder(n->l);
        cout << "  " << n->f->callsign << " (" << n->f->type << ", " << n->f->sector << ")" << endl;
        inorder(n->r);
    }

    // Delete every node (post-order: children first, then the node).
    // This frees the tree nodes only, not the Flight objects.
    void destroy(TNode* n) { if (!n) return; destroy(n->l); destroy(n->r); delete n; }

public:
    BSTflight() { root = nullptr; }               // start with an empty tree
    virtual ~BSTflight() { destroy(root); }       // free all nodes when the object dies

    // Public functions: these just start the recursion from the root.
    void insert(Flight* f) { root = ins(root, f); }
    void remove(const string& cs) { root = del(root, cs); }

    // Search by callsign. Goes left or right at each step (no recursion).
    // Returns the Flight, or nullptr if it is not in the tree.
   // Search for a flight by callsign (no recursion, just a loop).
// Returns the Flight if found, or nullptr if it is not in the tree.
    Flight* search(const string& cs) {
        TNode* c = root;                  // start at the top of the tree

        while (c) {                       // keep going until we fall off the tree
            // Found it: this node's callsign matches
            if (cs == c->f->callsign) {
                return c->f;
            }
            // Our callsign is smaller: the flight can only be on the left side
            else if (cs < c->f->callsign) {
                c = c->l;
            }
            // Our callsign is bigger: the flight can only be on the right side
            else {
                c = c->r;
            }
        }

        return nullptr;                   // reached an empty spot: not in the tree
    }

    void inorderTraversal() { inorder(root); }      // prints the manifest sorted by callsign
    int height() { return ht(root); }               // height of the whole tree (used in BST vs AVL test)
    void destroyTree() { destroy(root); root = nullptr; }   // empty the tree but keep using it
};

//  MODULE 5 : AVLflight (self-balancing version of the BST)
//  What it does: works exactly like BSTflight, but after every insert
//  or delete it checks if the tree has become lopsided and fixes it
//  with rotations. This keeps the height small (about log n).
//  It inherits everything from BSTflight and only replaces fix().
//  Balance factor of a node = height(left) - height(right)
//  AVL rule: the balance factor must always be -1, 0 or +1.

class AVLflight : public BSTflight {

    // ---- Single rotation to the RIGHT (used when the LEFT side is too tall) ----
    //        y                x
    //       / \              / \
    //      x   C    -->     A   y
    //     / \                  / \
    //    A   B                B   C
    TNode* rotateRight(TNode* y) {
        TNode* x = y->l;      // x is y's left child, it will become the new top
        y->l = x->r;          // x's right subtree (B) moves to y's left
        x->r = y;             // y becomes x's right child
        upd(y);               // y is lower now, so update its height FIRST
        upd(x);               // then update x (the new top)
        return x;             // x is the new root of this subtree
    }

    // ---- Single rotation to the LEFT (used when the RIGHT side is too tall) ----
    //      x                    y
    //     / \                  / \
    //    A   y      -->       x   C
    //       / \              / \
    //      B   C            A   B
    TNode* rotateLeft(TNode* x) {
        TNode* y = x->r;      // y is x's right child, it will become the new top
        x->r = y->l;          // y's left subtree (B) moves to x's right
        y->l = x;             // x becomes y's left child
        upd(x);               // x is lower now, so update its height FIRST
        upd(y);               // then update y (the new top)
        return y;             // y is the new root of this subtree
    }

    // ---- Double rotation: Left-Right (LR case) ----
    // The left child is heavy on ITS RIGHT side, so a single right
    // rotation is not enough. First rotate the left child to the left,
    // then rotate the node itself to the right.
    TNode* rotateLeftRight(TNode* n) {
        n->l = rotateLeft(n->l);   // step 1: fix the left child
        return rotateRight(n);     // step 2: rotate the node
    }

    // ---- Double rotation: Right-Left (RL case) ----
    // The right child is heavy on ITS LEFT side. First rotate the right
    // child to the right, then rotate the node itself to the left.
    TNode* rotateRightLeft(TNode* n) {
        n->r = rotateRight(n->r);  // step 1: fix the right child
        return rotateLeft(n);      // step 2: rotate the node
    }

protected:
    // Replaces BSTflight::fix(). Called on the way back up after every
    // insert and delete, so every node on the path gets checked.
    TNode* fix(TNode* n) override {
        upd(n);                            // first refresh this node's height

        int b = ht(n->l) - ht(n->r);       // balance factor

        // ---- LEFT side too tall (b > 1) ----
        if (b > 1) {
            // LR case: the left child leans to the right -> double rotation
            if (ht(n->l->l) < ht(n->l->r)) {
                n = rotateLeftRight(n);
            }
            // LL case: the left child leans left (or is even) -> single rotation
            else {
                n = rotateRight(n);
            }
        }
        // ---- RIGHT side too tall (b < -1) ----
        else if (b < -1) {
            // RL case: the right child leans to the left -> double rotation
            if (ht(n->r->r) < ht(n->r->l)) {
                n = rotateRightLeft(n);
            }
            // RR case: the right child leans right (or is even) -> single rotation
            else {
                n = rotateLeft(n);
            }
        }

        return n;   // return the (possibly new) top of this subtree
    }
};


// MODULE 6 : SpaceGraph
//  The airspace. Sectors (and runways) are VERTICES, corridors are
//  undirected EDGES whose weight is the travel time in ticks.
//  Stored twice: adjacency list (fast neighbour walk for BFS/DFS) and
//  adjacency matrix (fast weight lookup for Dijkstra / Kruskal).
//  Both are always kept in sync, also when a cyber attack cuts a corridor.


class SpaceGraph {
public:
    struct Edge { int to, w; Edge* next; };
private:
    string names[MAX_V];
    Edge* adj[MAX_V];
    int** mat;
    int n;

    void dropEdge(int a, int b) {       // delete the edge a->b from a's list
        Edge* p = nullptr;
        Edge* c = adj[a];

        while (c && c->to != b) {
            p = c;
            c = c->next;
        }

        if (!c)
            return;

        if (p)
            p->next = c->next;
        else
            adj[a] = c->next;

        delete c;
    }

public:
    SpaceGraph() {
        n = 0;
        mat = new int* [MAX_V];

        for (int i = 0; i < MAX_V; i++) {
            mat[i] = new int[MAX_V]();
            adj[i] = nullptr;
        }
    }

    ~SpaceGraph() {
        for (int i = 0; i < MAX_V; i++) {
            while (adj[i]) {
                Edge* e = adj[i];
                adj[i] = e->next;
                delete e;
            }
            delete[] mat[i];
        }
        delete[] mat;
    }

    int addSector(const string& name) {
        names[n] = name;
        return n++;
    }

    void addCorridor(int a, int b, int w) {      // undirected: add both directions in both structures
        if (mat[a][b] > 0) {                     // corridor already exists: only update its weight, no duplicate edge
            for (Edge* e = adj[a]; e; e = e->next)
                if (e->to == b)
                    e->w = w;
            for (Edge* e = adj[b]; e; e = e->next)
                if (e->to == a)
                    e->w = w;
            mat[a][b] = mat[b][a] = w;
            return;
        }
        adj[a] = new Edge{ b, w, adj[a] };
        adj[b] = new Edge{ a, w, adj[b] };
        mat[a][b] = mat[b][a] = w;
    }

    void removeCorridor(int a, int b) {
        dropEdge(a, b);
        dropEdge(b, a);
        mat[a][b] = mat[b][a] = 0;
    }

    int getWeight(int a, int b) { return mat[a][b]; }          // 0 = no corridor
    int getSectorCount() { return n; }
    string nameOf(int i) { return names[i]; }
    int indexOf(const string& name) {
        for (int i = 0; i < n; i++)
            if (names[i] == name)
                return i;
        return -1;
    }

    bool isRunway(int i) { return names[i].substr(0, 6) == "Runway"; }
    Edge* first(int u) { return adj[u]; }

    void displayAdjacencyList() {
        cout << "--- Adjacency List ---" << endl;
        for (int i = 0; i < n; i++) {
            cout << i << " " << names[i] << " :";
            for (Edge* e = adj[i]; e; e = e->next)
                cout << " -> " << names[e->to] << "(" << e->w << ")";
            cout << endl;
        }
    }

    void displayAdjacencyMatrix() {
        cout << "--- Adjacency Matrix (row/col = sector index, 0 = no corridor) ---" << endl;
        for (int i = 0; i < n; i++) {
            cout << (i < 10 ? " " : "") << i << " |";
            for (int j = 0; j < n; j++) cout << (mat[i][j] < 10 ? "  " : " ") << mat[i][j];
            cout << endl;
        }
    }

    void listSectors() {
        for (int i = 0; i < n; i++)
            cout << "  [" << i << "] " << names[i] << endl;
    }
};

//  MODULE 7 : RadarSweep
//  BFS (uses the Queue template) explores sector by sector in rings;
//  DFS (uses the Stack template) dives deep first.
//  Used for: radar sweep display, "is X reachable from Y", and the
//  missing-flight search (BFS from the Control Tower, index 0).

class RadarSweep {
    SpaceGraph& g;
    // BFS core: fills visit order, hop level and parent of every vertex
    int core(int src, int* order, int* lvl, int* par) {
        int n = g.getSectorCount();
        int cnt = 0;
        bool seen[MAX_V];

        for (int i = 0; i < n; i++) {
            seen[i] = false;
            lvl[i] = -1;
            par[i] = -1;
        }

        Queue<int> q;
        q.push(src);
        seen[src] = true;
        lvl[src] = 0;

        while (!q.empty()) {
            int u = q.pop();
            order[cnt++] = u;
            for (SpaceGraph::Edge* e = g.first(u); e; e = e->next)
                if (!seen[e->to]) {
                    seen[e->to] = true;
                    lvl[e->to] = lvl[u] + 1;
                    par[e->to] = u;
                    q.push(e->to);
                }
        }
        return cnt;
    }
public:
    RadarSweep(SpaceGraph& gr) : g(gr) {}

    int bfsFrom(int src) {          // prints level by level, returns number of visited sectors
        int order[MAX_V];
        int lvl[MAX_V];
        int par[MAX_V];

        int cnt = core(src, order, lvl, par);
        int cur = -1;

        cout << "BFS from " << g.nameOf(src) << ":" << endl;

        for (int i = 0; i < cnt; i++) {
            if (lvl[order[i]] != cur) {
                cur = lvl[order[i]];
                cout << endl << "  Level " << cur << ": ";
            }
            cout << g.nameOf(order[i]) << " | ";
        }

        cout << endl;
        return cnt;
    }

    void withinHops(int src, int k) {
        int order[MAX_V];
        int lvl[MAX_V];
        int par[MAX_V];

        int cnt = core(src, order, lvl, par);
        cout << "Sectors within " << k << " hops of " << g.nameOf(src) << ": ";

        for (int i = 0; i < cnt; i++) {
            if (lvl[order[i]] <= k) {
                cout << g.nameOf(order[i]) << " | ";
            }
        }
        cout << endl;
    }

    void dfsFrom(int src) {
        bool seen[MAX_V];
        int n = g.getSectorCount();

        for (int i = 0; i < n; i++)
            seen[i] = false;

        Stack<int> st;
        st.push(src);

        cout << "DFS from " << g.nameOf(src) << ": ";

        while (!st.empty()) {
            int u = st.pop();

            if (seen[u])
                continue;

            seen[u] = true;
            cout << g.nameOf(u) << " -> ";

            for (SpaceGraph::Edge* e = g.first(u); e; e = e->next)
                if (!seen[e->to])
                    st.push(e->to);
        }
        cout << "END" << endl;
    }
    // cheap yes/no path check (BFS). The engine uses this kind of check; the
    // full Dijkstra is only run when the player asks for it or plans a route.
    bool isReachable(int a, int b) {
        int o[MAX_V];
        int l[MAX_V];
        int p[MAX_V];

        core(a, o, l, p);
        return l[b] >= 0;
    }

    // BFS from the Control Tower (index 0) to the last known sector, prints the path
    bool searchMissingFlight(int lastKnown) {
        int o[MAX_V];
        int l[MAX_V];
        int p[MAX_V];
        core(0, o, l, p);

        if (l[lastKnown] < 0)
            return false;

        int path[MAX_V];
        int len = 0;

        for (int v = lastKnown; v != -1; v = p[v])
            path[len++] = v;      // walk parents back to the tower

        cout << "Path: ";
        for (int i = len - 1; i >= 0; i--)
            cout << g.nameOf(path[i]) << (i ? " -> " : "");
        cout << endl;

        return true;
    }
};

//  MODULE 8 : RouteFinder
//  Dijkstra's shortest path with our own min-heap (Heap template) and
//  parent tracing to rebuild the route. Weights = corridor travel time.
//    Dijkstra is NOT run behind the player's back every tick. It runs
//      - once when a flight is created (to give it a planned route),
//      - when the player clears / reroutes a flight (07 / 08),
//      - when the player asks for it (20),
//    so a cyber attack that cuts a corridor really blocks flights until
//    the player reacts.

struct Route {
    int path[MAX_V];
    int len;
    int cost;
};     // len < 2 means "no route"

class RouteFinder {
    SpaceGraph& g;
public:
    RouteFinder(SpaceGraph& gr) : g(gr) {}

    Route findFastestRoute(int src, int dest) {
        const int INF = 999999;
        int n = g.getSectorCount();

        int dist[MAX_V];
        int par[MAX_V];
        bool done[MAX_V];

        for (int i = 0; i < n; i++) {
            dist[i] = INF;
            par[i] = -1;
            done[i] = false;
        }

        Heap<int> h;
        dist[src] = 0;
        h.push(0, src);
        while (!h.empty()) {
            int u = h.pop();
            if (done[u])
                continue;
            done[u] = true;

            for (int v = 0; v < n; v++) {               // edge weights from the adjacency matrix
                int w = g.getWeight(u, v);
                if (w > 0 && !done[v] && dist[u] + w < dist[v]) {
                    dist[v] = dist[u] + w;
                    par[v] = u;
                    h.push(dist[v], v);
                }
            }
        }

        Route r;
        r.len = 0;
        r.cost = -1;

        if (dist[dest] >= INF)
            return r;                // unreachable (e.g. corridor disabled)

        int tmp[MAX_V];
        int c = 0;

        for (int v = dest; v != -1; v = par[v])
            tmp[c++] = v;       // parent tracing, dest -> src

        for (int i = c - 1; i >= 0; i--)
            r.path[r.len++] = tmp[i];  // reverse into src -> dest

        r.cost = dist[dest]; return r;
    }

    void printRoute(Route r) {
        if (r.len < 2) {
            cout << "No route available." << endl;
            return;
        }

        for (int i = 0; i < r.len; i++)
            cout << g.nameOf(r.path[i]) << (i < r.len - 1 ? " -> " : "");

        cout << endl << "Total travel time: " << r.cost << " ticks" << endl;
    }
    // nearest EMERGENCY-capable runway (Runway 12 or 09) from a sector, -1 if none reachable
    int nearestEmergencyRunway(int src) {
        int a = g.indexOf("Runway 12");
        int b = g.indexOf("Runway 09");
        int best = -1;
        int bc = 999999;

        int c[2] = { a, b };
        for (int i = 0; i < 2; i++)
            if (c[i] >= 0) {
                Route r = findFastestRoute(src, c[i]);
                if (r.len > 1 && r.cost < bc) {
                    bc = r.cost;
                    best = c[i];
                }
            }
        return best;
    }
};


//  Integration & Game: Modules 9 (RadarMST), 10 (GameEngine), 11 (LeaderBoard)


// =====================================================================
//   MODULE 9 : RadarMST
//  Kruskal's minimum spanning tree: the cheapest set of corridors that
//  still connects every sector. Own insertion sort + union-find (disjoint
//  sets with path compression). If a cyber attack disabled a corridor the
//  graph may be split, so we get a forest and print a warning.
// =====================================================================
class RadarMST {
    SpaceGraph& g;
    struct E { int a, b, w; };
    E all[60], tree[MAX_V]; int ne, nt, total, n; int par[MAX_V];
    int findSet(int x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; }   // path halving
    void resetSets() { for (int i = 0; i < n; i++) par[i] = i; }
public:
    RadarMST(SpaceGraph& gr) : g(gr) { ne = nt = total = n = 0; }
    void computeMST() {
        n = g.getSectorCount(); ne = nt = total = 0;
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)          // collect every corridor once
            if (g.getWeight(i, j) > 0 && ne < 60) { E e = { i, j, g.getWeight(i, j) }; all[ne++] = e; }
        for (int i = 1; i < ne; i++) {                                        // insertion sort by weight (no std::sort)
            E key = all[i]; int j = i - 1;
            while (j >= 0 && all[j].w > key.w) { all[j + 1] = all[j]; j--; }
            all[j + 1] = key;
        }
        resetSets();
        for (int i = 0; i < ne; i++) {                                        // take the cheapest edge that joins two components
            int ra = findSet(all[i].a), rb = findSet(all[i].b);
            if (ra != rb) { par[ra] = rb; tree[nt++] = all[i]; total += all[i].w; }
        }
    }
    void displayMST() {
        cout << "--- Minimum Radar Coverage (Kruskal MST) ---" << endl;
        for (int i = 0; i < nt; i++) cout << "  " << g.nameOf(tree[i].a) << " <-> " << g.nameOf(tree[i].b) << " (" << tree[i].w << ")" << endl;
        cout << "Total cost: " << total << " | corridors used: " << nt << " of " << n << " sectors" << endl;
        if (nt != n - 1) cout << "Warning: airspace is currently split into separate parts (corridor disabled)." << endl;
    }
    void verifyConnectivity() {   // proof of minimality: remove each MST edge in turn and count components
        cout << "--- Minimality proof: remove each MST edge ---" << endl;
        for (int skip = 0; skip < nt; skip++) {
            resetSets(); int comps = n;
            for (int k = 0; k < nt; k++) if (k != skip) { int ra = findSet(tree[k].a), rb = findSet(tree[k].b); if (ra != rb) { par[ra] = rb; comps--; } }
            cout << "  Without " << g.nameOf(tree[skip].a) << " <-> " << g.nameOf(tree[skip].b) << ": " << comps << " parts" << (comps > 1 ? " (DISCONNECTED)" : "") << endl;
        }
    }
};

// =====================================================================
//   MODULE 11 : LeaderBoard
//  Persistent results in leaderboard.txt (one line per game, fields
//  separated by '|'). Also holds the file loaders for flights, crew,
//  airspace and scenario so all file I/O lives in one place.
// =====================================================================
// one scheduled event of scenario.txt (a flight, cyber alert or missing flight)
struct Event { int tick, pax, fuel; string type, callsign, aircraft, airline, sector, runway, threat; bool used; };

// splits "a|b|c" into fields; returns how many fields the line has
inline int splitBar(const string& line, string* out, int maxN) {
    int n = 0; string cur;
    for (int i = 0; i < (int)line.size(); i++) {
        if (line[i] == '|') { if (n < maxN) out[n] = cur; n++; cur = ""; }
        else cur += line[i];
    }
    if (n < maxN) out[n] = cur;
    return n + 1;
}
// ranking: WIN above LOSE, then higher credibility, then more ticks, then newest date
inline bool betterEntry(string* a, string* b) {
    bool aw = a[2] == "WIN", bw = b[2] == "WIN";
    if (aw != bw) return aw;
    int ca = atoi(a[3].c_str()), cb = atoi(b[3].c_str()); if (ca != cb) return ca > cb;
    int ta = atoi(a[4].c_str()), tb = atoi(b[4].c_str()); if (ta != tb) return ta > tb;
    return a[8] > b[8];
}

class LeaderBoard {
public:
    // flights.txt: callsign type airline origin dest pax fuel sector runway priority arrivalTick
    int loadFlights(const string& fn, Registration& r, SpaceGraph& g) {
        ifstream in(fn.c_str());
        if (!in) { cout << "[ATC Error] Cannot open " << fn << endl; return 0; }
        string cs, type, air, org, dst, sec, rw; int pax, fuel, pri, arr, n = 0;
        while (in >> cs >> type >> air >> org >> dst >> pax >> fuel >> sec >> rw >> pri >> arr) {
            Flight* f = new Flight;
            f->callsign = upper(cs); f->type = fixName(type); f->airline = fixName(air); f->origin = fixName(org); f->dest = fixName(dst);
            f->pax = pax; f->fuel = fuel; f->sector = fixName(sec); f->runway = fixName(rw); f->priority = pri; f->arrivalTick = arr;
            f->window = windowFor(pri);
            int si = g.indexOf(f->sector), ri = g.indexOf(f->runway);
            // validate: sector and runway must exist, priority 1..9, callsign unique
            if (si < 0 || ri < 0 || !g.isRunway(ri) || g.isRunway(si) || pri < 1 || pri > 9 || fuel <= 0 || !r.addFlight(f)) {
                cout << "[ATC Error] Skipping bad flight record " << cs << endl; delete f; continue;
            }
            n++;
        }
        return n;
    }
    // crew.txt: employeeID name role callsign
    int loadCrew(const string& fn, Registration& r) {
        ifstream in(fn.c_str());
        if (!in) { cout << "[ATC Error] Cannot open " << fn << endl; return 0; }
        string id, name, role, cs; int n = 0;
        while (in >> id >> name >> role >> cs) { Crew* c = new Crew{ id, fixName(name), fixName(role), upper(cs), nullptr }; r.addCrew(c); n++; }
        return n;
    }
    // airspace.txt: first line = sector count, then one name per line, then "a b weight" corridors
    bool loadAirspace(const string& fn, SpaceGraph& g) {
        ifstream in(fn.c_str()); int n;
        if (!in || !(in >> n) || n < 2 || n > MAX_V) { cout << "[ATC Error] airspace.txt missing or corrupt." << endl; return false; }
        string line; getline(in, line);
        for (int i = 0; i < n; i++) { getline(in, line); if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1); g.addSector(line); }
        int a, b, w;
        while (in >> a >> b >> w) {
            if (a < 0 || b < 0 || a >= n || b >= n || a == b || w <= 0) { cout << "[ATC Error] Bad corridor skipped." << endl; continue; }
            g.addCorridor(a, b, w);
        }
        return true;
    }
    // scenario.txt: tick type callsign aircraft airline sector runway pax fuel threat
    int loadScenario(const string& fn, Event* ev, int maxN) {
        ifstream in(fn.c_str());
        if (!in) { cout << "[ATC Error] Cannot open " << fn << endl; return 0; }
        int n = 0; Event e; e.used = false;
        while (n < maxN && in >> e.tick >> e.type >> e.callsign >> e.aircraft >> e.airline >> e.sector >> e.runway >> e.pax >> e.fuel >> e.threat) ev[n++] = e;
        return n;
    }
    // append one result line: id|CRO|result|credibility|ticks|crashes|hijacks|breaches|date
    void saveResult(const string& cro, const string& result, int cred, int ticks, int crashes, int hijacks, int breaches) {
        int lines = 0; string tmp;
        { ifstream in("leaderboard.txt"); while (getline(in, tmp)) lines++; }
        char buf[32]; time_t t = time(0); strftime(buf, 32, "%Y-%m-%d_%H:%M:%S", localtime(&t));
        ofstream out("leaderboard.txt", ios::app);
        out << lines + 1 << "|" << cro << "|" << result << "|" << cred << "|" << ticks << "|" << crashes << "|" << hijacks << "|" << breaches << "|" << buf << endl;
        cout << "Result saved to leaderboard." << endl;
    }
    void displayLeaderboard() {
        ifstream in("leaderboard.txt");
        if (!in) { cout << "No results saved yet." << endl; return; }
        static string rows[200][9]; int idx[200], n = 0; string line;
        while (n < 200 && getline(in, line)) if (splitBar(line, rows[n], 9) == 9) { idx[n] = n; n++; }
        for (int i = 1; i < n; i++) {       // insertion sort by the ranking rules (no std::sort)
            int key = idx[i], j = i - 1;
            while (j >= 0 && betterEntry(rows[key], rows[idx[j]])) { idx[j + 1] = idx[j]; j--; }
            idx[j + 1] = key;
        }
        cout << "=============== LEADERBOARD ===============" << endl;
        cout << "Rank | #|CRO|Result|Cred|Ticks|Crash|Hijack|Breach|Date" << endl;
        for (int i = 0; i < n; i++) {
            cout << i + 1 << " | ";
            for (int c = 0; c < 9; c++) cout << rows[idx[i]][c] << (c < 8 ? "|" : "");
            cout << endl;
        }
    }
};

// =====================================================================
//  MODULE 10 : GameEngine
//  Ties every module into the game loop. One TICK = one turn = 30 s.
//  Each turn the player gets 2 actions; the world then advances by itself:
//      fuel burn -> flights move / land / crash -> cyber and missing-flight
//      timers -> next tick (new events spawn from scenario.txt).
// =====================================================================
struct Cyber { bool used, countered, cut, breached; string group, sector; int start, window, ea, eb, ew; };
struct Missing { bool used, found, expired; string name, sector; int window, cred, start; };

class GameEngine {
    // ---- the modules the engine owns ----
    Registration reg; EmergencyLanding emerg; CommandHistory hist; BSTflight bst; AVLflight avl;
    SpaceGraph g; RadarSweep radar; RouteFinder route; RadarMST mst; LeaderBoard lb;
    Event ev[60]; int nev; Cyber cy[5]; Missing ms[8];
    string cro, cause;
    int tick, maxTicks, cred, actions, nextId, landed, resolved, crashes, hijacks, breaches, foundCnt, warCnt;
    bool over, won;

    // ---------- basic helpers ----------
    void lose(const string& why) { if (!over) { over = true; won = false; cause = why; } }
    void addCred(int n) {
        cred += n; if (cred > 200) cred = 200;                      // credibility is capped at 200
        cout << "Credibility " << (n >= 0 ? "+" : "") << n << " -> " << cred << endl;
        if (cred <= 0) { cred = 0; lose("Credibility reached zero"); }
    }
    bool cyberOn() { for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered) return true; return false; }
    bool towerDegraded() { for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered && tick - cy[i].start >= cy[i].window) return true; return false; }
    // wrong command: -5 credibility, -10 while a cyber alert is active
    void wrong(const string& why) { cout << "[ATC Error] " << why << endl; addCred(cyberOn() ? -10 : -5); }
    void box(const string& a, const string& b = "", const string& c = "", const string& d = "") {
        cout << "+==========================================================+" << endl << "| " << a << endl;
        if (b != "") cout << "| " << b << endl;
        if (c != "") cout << "| " << c << endl;
        if (d != "") cout << "| " << d << endl;
        cout << "+==========================================================+" << endl;
    }
    // put a flight in the normal queue or the emergency heap (not if it is already cleared)
    void dispatch(Flight* f) {
        emerg.remove(f);
        if (f->cleared) return;
        if (f->priority == 9) emerg.enqueueNormal(f); else emerg.insertEmergency(f);
    }
    void removeAll(Flight* f) {      // remove from queue/heap, BST, AVL, list and hash table
        string cs = f->callsign;
        emerg.remove(f); bst.remove(cs); avl.remove(cs); reg.removeFlight(cs);
    }
    int left(int start, int window) { return window - (tick - start); }

    // ---------- planned routes (Dijkstra is used only here, never every tick) ----------
    void storeRoute(Flight* f, const Route& r) {
        f->routeLen = r.len; f->routePos = 0;
        for (int i = 0; i < r.len; i++) f->route[i] = r.path[i];
    }
    // plan from the flight's current sector to its assigned runway; false if no path exists
    bool planRoute(Flight* f) {
        int s = g.indexOf(f->sector), d = g.indexOf(f->runway);
        Route r = route.findFastestRoute(s, d);
        if (r.len < 2) { f->routeLen = f->routePos = 0; return false; }
        storeRoute(f, r); return true;
    }
    // true when the next corridor of the flight's plan has been disabled
    bool routeBlocked(Flight* f) {
        if (f->wait > 0 || f->routeLen < 2 || f->routePos >= f->routeLen - 1) return false;
        return g.getWeight(f->route[f->routePos], f->route[f->routePos + 1]) <= 0;
    }

    // create a flight and register it in every structure
    Flight* newFlight(const string& cs, const string& type, const string& airline, const string& sector, const string& runway, int pax, int fuel, int prio, const string& threat) {
        int s = g.indexOf(sector), r = g.indexOf(runway);
        if (s < 0 || r < 0 || !g.isRunway(r) || g.isRunway(s)) { cout << "[ATC Error] Bad sector/runway for " << cs << endl; return nullptr; }
        Flight* f = new Flight;
        f->callsign = cs; f->type = type; f->airline = airline; f->origin = "Unknown"; f->dest = "BitLand"; f->threat = threat;
        f->sector = sector; f->runway = runway; f->pax = pax; f->fuel = fuel; f->priority = prio; f->arrivalTick = tick; f->window = windowFor(prio, threat);   // FIX: pass the threat group so hijack windows differ per group
        if (!reg.addFlight(f)) { cout << "[ATC Error] Duplicate callsign or registry full: " << cs << endl; delete f; return nullptr; }
        bst.insert(f); avl.insert(f); dispatch(f);
        planRoute(f);
        return f;
    }

    // ---------- snapshots for undo / redo ----------
    Snap cap(Flight* f) {
        Snap s; s.kind = 0; s.alertIdx = 0; s.delta = 0; s.chain = 0; s.callsign = f->callsign; s.runway = f->runway; s.sector = f->sector;
        s.priority = f->priority; s.window = f->window; s.arrival = f->arrivalTick; s.cleared = f->cleared; s.handled = f->handled; s.cut = false;
        return s;
    }
    Snap capCyber(int i) {
        Snap s; s.kind = 1; s.alertIdx = i; s.delta = 0; s.chain = 0; s.priority = s.window = s.arrival = 0; s.cleared = false;
        s.handled = cy[i].countered; s.cut = cy[i].cut; return s;
    }
    void setCut(Cyber& c, bool want) {    // cut or restore the corridor of a cyber alert
        if (want && !c.cut) { c.ew = g.getWeight(c.ea, c.eb); if (c.ew > 0) g.removeCorridor(c.ea, c.eb); c.cut = true; }
        else if (!want && c.cut) { if (c.ew > 0) g.addCorridor(c.ea, c.eb, c.ew); c.cut = false; }
    }
    // apply one saved snapshot and store the CURRENT state on the opposite stack.
    // FIX: returns false (silently) when the flight no longer exists, so the caller can
    //      treat it as a wrong command instead of a successful action.
    bool restore(Snap s, bool isUndo) {
        Snap cur;
        if (s.kind == 0) {
            Flight* f = reg.find(s.callsign);
            if (!f) return false;                                      // flight already landed / crashed
            cur = cap(f);
            // the sector is NOT restored: the flight keeps flying while the player undoes
            f->runway = s.runway; f->priority = s.priority; f->window = s.window; f->arrivalTick = s.arrival; f->cleared = s.cleared; f->handled = s.handled;
            dispatch(f); planRoute(f);
        }
        else {
            cur = capCyber(s.alertIdx);
            cy[s.alertIdx].countered = s.handled; setCut(cy[s.alertIdx], s.cut);
        }
        cur.delta = s.delta; cur.chain = s.chain;
        if (isUndo) hist.pushRedoOnly(cur); else hist.pushUndoOnly(cur);
        if (s.delta) addCred(isUndo ? -s.delta : s.delta);
        cout << (isUndo ? "Undo done for " : "Redo done for ") << (s.kind == 0 ? s.callsign : "cyber alert") << endl;
        return true;
    }
    // undo or redo one whole command (a command may consist of several snapshots)
    // FIX: if nothing could be restored this is ONE wrong command (-5 / -10, no action charged)
    bool applyGroup(bool isUndo) {
        Snap s;
        if (!(isUndo ? hist.undo(s) : hist.redo(s))) { wrong(isUndo ? "Nothing to undo." : "Nothing to redo."); return false; }
        Snap ex[8]; int n = s.chain > 8 ? 8 : s.chain;
        for (int i = 0; i < n; i++) if (!(isUndo ? hist.undo(ex[i]) : hist.redo(ex[i]))) { n = i; break; }
        bool any = false;
        for (int i = n - 1; i >= 0; i--) if (restore(ex[i], isUndo)) any = true;   // members first, so the main snapshot ends on top
        if (restore(s, isUndo)) any = true;
        if (!any) { wrong(s.callsign + " is no longer active; nothing to restore."); return false; }
        return true;
    }
    // push the undo snapshots of one command: group members first, main snapshot last
    void commitSnap(Snap b, Snap* ex, int nex) {
        for (int i = 0; i < nex; i++) hist.pushUndoOnly(ex[i]);
        b.chain = nex; hist.pushSnapshot(b);
    }

    // war / hijack handled: pay credibility, the aircraft returns to the normal flow.
    // ONE intercept clears every hostile in the same sector (manual); extras are saved in ex[] for undo.
    int resolveThreat(Flight* f, Snap* ex, int& nex) {
        int delta = (f->priority == 1) ? 30 : 20;
        if (f->priority == 1) {
            warCnt++; cout << "CRO: \"Bandit " << f->callsign << " intercepted, interceptors engaged.\"" << endl;
            for (Flight* o = reg.head; o; o = o->next)
                if (o != f && o->priority == 1 && !o->handled && o->sector == f->sector && nex < 8) {
                    ex[nex++] = cap(o);
                    o->handled = true; o->priority = 9; o->window = windowFor(9); resolved++; dispatch(o);
                    cout << "Same sector: bandit " << o->callsign << " intercepted as well." << endl;
                }
        }
        else cout << "Intercept team dispatched. HIJACK on " << f->callsign << " countered." << endl;
        f->handled = true; f->priority = 9; f->window = windowFor(9); resolved++;
        dispatch(f); addCred(delta);
        return delta;
    }

    // ---------- automatic spawn from scenario.txt ----------
    void spawnEvent(Event& e) {
        e.used = true;
        if (e.type == "CYBER") {
            int k = 0; while (k < 5 && cy[k].used) k++;
            if (k == 5) return;
            // candidate corridors: both ends are sectors (no runway, not the Restricted Zone)
            int ca[40], cb[40], nc = 0, n = g.getSectorCount(), rz = g.indexOf("Restricted Zone");
            for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
                if (g.getWeight(i, j) > 0 && !g.isRunway(i) && !g.isRunway(j) && i != rz && j != rz && nc < 40) { ca[nc] = i; cb[nc] = j; nc++; }
            Cyber& c = cy[k];
            c.used = true; c.countered = c.cut = c.breached = false; c.group = fixName(e.callsign); c.sector = fixName(e.sector); c.start = tick;
            c.window = c.group == "Leak Air" ? 3 : (c.group == "Crack Heap" ? 1 : 2);
            if (nc > 0) { int p = rnd(nc); c.ea = ca[p]; c.eb = cb[p]; }
            else { c.ea = c.eb = 0; }
            c.ew = 0;
            box("*** CYBER ALERT ***", "Radar relay (" + c.sector + ") reports intrusion by " + c.group + ".", "PRIORITY: CYBER (Level 3)  WINDOW: " + to_string(c.window) + " ticks", "If not countered: 1 corridor disabled, then tower degraded.");
            return;
        }
        if (e.type == "MISSING") {
            int k = 0; while (k < 8 && ms[k].used) k++;
            if (k == 8) return;
            // FIX: the last known sector must exist, otherwise later searches would index outside the graph
            if (g.indexOf(fixName(e.sector)) < 0) { cout << "[ATC Error] Missing-flight event has an unknown sector: " << e.sector << endl; return; }
            Missing& m = ms[k]; m.used = true; m.found = m.expired = false; m.name = upper(e.callsign); m.sector = fixName(e.sector); m.window = e.pax; m.cred = e.fuel; m.start = tick;
            box("*** MISSING FLIGHT (SQUAWK 7600) ***", m.name + " lost radar contact over " + m.sector + ".", "BFS search window: " + to_string(m.window) + " ticks.", "Credibility threshold: " + to_string(m.cred) + " (current: " + to_string(cred) + ")");
            return;
        }
        int p = e.type == "WAR" ? 1 : e.type == "HIJACK" ? 2 : e.type == "FUEL" ? 5 : e.type == "MEDICAL" ? 6 : e.type == "WEATHER" ? 7 : e.type == "MECH" ? 8 : e.type == "NORMAL" ? 9 : 0;
        if (!p) { cout << "[ATC Error] Unknown scenario event " << e.type << endl; return; }
        Flight* f = newFlight(upper(e.callsign), fixName(e.aircraft), fixName(e.airline), fixName(e.sector), fixName(e.runway), e.pax, e.fuel, p, fixName(e.threat));
        if (!f) return;
        string w = to_string(f->window) + " ticks";
        if (p == 9) cout << "[New arrival] " << f->callsign << " enters BitLand airspace at " << f->sector << "." << endl;
        else if (p == 1) {
            box("*** CHECK SIX - WAR EVENT ***", f->callsign + ": \"Check six, bandit on your tail.\"", "THREAT: " + f->airline + " hostile  LOCATION: " + f->sector, "PRIORITY: WAR (Level 1)  WINDOW: " + w);
            for (Flight* o = reg.head; o; o = o->next) if (o != f && o->priority == 1 && !o->handled && o->sector == f->sector) { cout << "CRO: \"Furball, furball - multiple bandits in " << f->sector << "!\"" << endl; break; }
        }
        else if (p == 2) box("*** MAYDAY MAYDAY MAYDAY ***", f->callsign + ": \"Suspected hijack, squawking 7500. Request assistance.\"", "THREAT: " + f->threat, "PRIORITY: HIJACK (Level 2)  WINDOW: " + w);
        else box((p == 6 || p == 8) ? "*** MAYDAY MAYDAY MAYDAY ***" : "*** PAN-PAN PAN-PAN PAN-PAN ***", f->callsign + " (" + f->type + ") declares " + PRIO_NAME[p] + " emergency.", string("PRIORITY: ") + PRIO_NAME[p] + " (Level " + to_string(p) + ")  WINDOW: " + w);
    }

    // ---------- automatic simulation of one tick ----------
    void crash(Flight* f, const string& why) {
        cout << "*** SQUAWK 7700 *** " << f->callsign << " CRASHED (" << why << ")." << endl;
        hist.logCommand("CRASH", f->callsign, tick);
        string cs = f->callsign; removeAll(f);
        crashes++; addCred(-50); lose("Crash: " + cs + " (" + why + ")");
    }
    void landFlight(Flight* f) {
        string cs = f->callsign; int pr = f->priority; string rw = f->runway;
        cout << cs << " landed safely on " << rw << "." << endl;
        hist.logCommand("LANDED", cs, tick);
        removeAll(f); landed++; addCred(2);
        if (pr >= 5 && pr <= 8) {
            resolved++;
            if (rw == "Runway 04" || rw == "Runway 17") { cout << "Emergency landed on a non-emergency runway!" << endl; addCred(-10); }
        }
    }
    // one step along the PLANNED route. A disabled corridor stops the flight until the player reroutes.
    void move(Flight* f) {
        if (f->wait > 0) { f->wait--; return; }                    // still travelling along a long corridor
        if (f->routeLen < 2 || f->routePos >= f->routeLen - 1) { cout << "  " << f->callsign << " has no planned route to " << f->runway << " (holding). Use Reroute (08)." << endl; return; }
        int s = f->route[f->routePos], nx = f->route[f->routePos + 1], w = g.getWeight(s, nx);
        if (w <= 0) { cout << "  " << f->callsign << " BLOCKED: corridor " << g.nameOf(s) << " -> " << g.nameOf(nx) << " is disabled (holding). Reroute (08) or counter the attack." << endl; return; }
        if (g.isRunway(nx)) {
            if (!f->cleared) { cout << "  " << f->callsign << " in holding pattern over " << f->sector << " (not cleared)." << endl; return; }
            landFlight(f); return;
        }
        cout << "  " << f->callsign << " traversed " << f->sector << " -> " << g.nameOf(nx) << " (" << w << " ticks)." << endl;
        f->wait = w - 1; f->sector = g.nameOf(nx); f->routePos++;
    }
    void step(Flight* f) {
        if (f->fuel <= 0) { crash(f, "out of fuel"); return; }
        int lf = left(f->arrivalTick, f->window);
        if (f->priority < 9 && !f->handled && !f->cleared && lf <= 1) {   // emergency deadline reached
            if (f->priority == 1) { breaches++; lose("War failure: " + f->callsign + " not countered"); return; }
            if (f->priority == 2) { hijacks++; lose("Hijack: " + f->callsign + " not intercepted"); return; }
            if (f->priority == 6) { cout << "Passenger casualty on " << f->callsign << "!" << endl; addCred(-20); f->handled = true; }
            else { crash(f, string(PRIO_NAME[f->priority]) + " deadline expired"); return; }
        }
        move(f);
    }
    void advance() {
        cout << endl << "Simulation advance:" << endl;
        reg.updateAllFlights();                                        // fuel burn
        Flight* f = reg.head;
        while (f && !over) { Flight* nx = f->next; step(f); f = nx; }  // nx saved first: step() may delete f
        for (int i = 0; i < 5 && !over; i++) {                         // cyber alert timers
            Cyber& c = cy[i]; if (!c.used || c.countered) continue;
            int age = tick - c.start;
            if (age + 1 >= c.window && !c.cut) { setCut(c, true); cout << "CYBER: corridor " << g.nameOf(c.ea) << " <-> " << g.nameOf(c.eb) << " DISABLED." << endl; addCred(-15); }
            if (age >= c.window) cout << "CYBER: Control Tower degraded - routing now costs 2 actions." << endl;
            if (age + 1 >= c.window + 3 && !c.breached) { c.breached = true; breaches++; lose("Cyber breach by " + c.group); }
        }
        for (int i = 0; i < 8 && !over; i++) {                         // missing-flight timers
            Missing& m = ms[i];
            if (m.used && !m.found && !m.expired && left(m.start, m.window) <= 1) { m.expired = true; hijacks++; lose("Missing flight " + m.name + " breached Restricted Zone (hijack alarm)"); }
        }
    }

    // ---------- display ----------
    void displayState() {
        int sec = (tick - 1) * 30; int pend = 0;
        for (Flight* f = reg.head; f; f = f->next) if (f->priority < 9 && !f->handled && !f->cleared) pend++;
        for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered) pend++;
        for (int i = 0; i < 8; i++) if (ms[i].used && !ms[i].found && !ms[i].expired) pend++;
        cout << endl << "+==========================================================+" << endl;
        cout << "| TICK " << tick << " / " << maxTicks << "  |  Time: " << (sec / 60 < 10 ? "0" : "") << sec / 60 << ":" << (sec % 60 < 10 ? "0" : "") << sec % 60 << "  |  Actions: " << actions << "/2" << endl;
        cout << "+==========================================================+" << endl;
        cout << "| Credibility: " << cred << "   Active Flights: " << reg.count << "   Pending Emergencies: " << pend << endl;
        cout << "| RADAR" << endl;
        for (Flight* f = reg.head; f; f = f->next) {
            cout << "| [" << f->sector << "] " << f->callsign << " " << f->type << " -> " << f->runway << " fuel:" << f->fuel << " " << PRIO_NAME[f->priority];
            if (f->priority < 9 && !f->handled && !f->cleared) cout << " (deadline " << left(f->arrivalTick, f->window) << ")";
            if (f->cleared) cout << " CLEARED";
            if (routeBlocked(f)) cout << " ROUTE BLOCKED";
            if (f->fuel <= 3) cout << " LOW FUEL!";
            cout << " Pilot: " << reg.pilotOf(f->callsign) << endl;
        }
        for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered) cout << "| CYBER ALERT: " << cy[i].group << " at " << cy[i].sector << " (deadline " << left(cy[i].start, cy[i].window) << ")" << (cy[i].cut ? " CORRIDOR DOWN" : "") << endl;
        for (int i = 0; i < 8; i++) if (ms[i].used && !ms[i].found && !ms[i].expired) cout << "| MISSING: " << ms[i].name << " last seen " << ms[i].sector << " (deadline " << left(ms[i].start, ms[i].window) << ", needs cred " << ms[i].cred << ")" << endl;
        cout << "+==========================================================+" << endl;
    }
    void displayPending() {
        emerg.displayNormalQueue(); emerg.displayHeap();
        for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered) cout << "Cyber alert #" << i + 1 << ": " << cy[i].group << " at " << cy[i].sector << endl;
        for (int i = 0; i < 8; i++) if (ms[i].used && !ms[i].found && !ms[i].expired) cout << "Missing flight: " << ms[i].name << " (" << ms[i].sector << ")" << endl;
    }

    // ---------- player input helpers (every wrong input costs credibility, never crashes) ----------
    Flight* askFlight() {
        cout << "Callsign: "; string cs = upper(readWord());
        Flight* f = reg.find(cs);
        if (!f) wrong("Flight " + cs + " not found.");
        return f;
    }
    int askRunway() {
        cout << "Runway number (e.g. 12): "; int n = readInt();
        int r = (n < 0 || n > 99) ? -1 : g.indexOf("Runway " + string(n < 10 ? "0" : "") + to_string(n));
        if (r < 0) wrong("Runway does not exist.");
        return r;
    }
    int askSector() {
        g.listSectors(); cout << "Sector index: "; int s = readInt();
        if (s < 0 || s >= g.getSectorCount()) { wrong("Invalid sector."); return -1; }
        return s;
    }

    // ---------- the menu actions ----------
    bool opRegisterAircraft() {                                               // [01]
        cout << "Enter: callsign type airline origin destination (use _ for spaces)" << endl;
        string cs = upper(readWord()), type = readWord(), air = readWord(), org = readWord(), dst = readWord();
        cout << "Passengers: "; int pax = readInt(); cout << "Fuel (ticks): "; int fuel = readInt();
        cout << "Current sector (use _ for spaces): "; string sec = fixName(readWord()); cout << "Runway: "; string rw = fixName(readWord());
        if (pax < 0 || fuel <= 0) { wrong("Invalid passengers or fuel."); return false; }
        if (rw.size() == 1) rw = "0" + rw;                                    // FIX: "9" becomes "09"
        if (rw.size() <= 2) rw = "Runway " + rw;                              // allow typing just "12"
        Flight* f = newFlight(cs, fixName(type), fixName(air), sec, rw, pax, fuel, 9, "");
        if (!f) { wrong("Registration failed."); return false; }
        f->origin = fixName(org); f->dest = fixName(dst);
        cout << "Aircraft " << cs << " registered." << endl; hist.logCommand("REGISTER", cs, tick); return true;
    }
    bool opRegisterCrew() {                                                   // [02]
        cout << "Enter: employeeID name role callsign (use _ for spaces)" << endl;
        string id = readWord(), name = readWord(), role = readWord(), cs = upper(readWord());
        if (!reg.find(cs)) { wrong("Callsign " + cs + " not active."); return false; }
        reg.addCrew(new Crew{ id, fixName(name), fixName(role), cs, nullptr });
        cout << "Crew member added." << endl; hist.logCommand("CREW", cs, tick); return true;
    }
    bool opSearch() {                                                         // [03] hash lookup, cross-checked in both trees
        Flight* f = askFlight(); if (!f) return false;
        reg.printFlight(f);
        cout << "Hash: found | BST: " << (bst.search(f->callsign) ? "found" : "missing") << " | AVL: " << (avl.search(f->callsign) ? "found" : "missing") << endl;
        return true;
    }
    void randomSectorAndRunway(int& s, int& r) {
        int n = g.getSectorCount();
        do { s = rnd(n); } while (g.isRunway(s) || g.nameOf(s) == "Restricted Zone");
        do { r = rnd(n); } while (!g.isRunway(r));
    }
    bool opAddNormal() {                                                      // [04]
        int s, r; randomSectorAndRunway(s, r);
        static const char* types[3] = { "Airbus A320neo", "ATR 72", "Viking DHC-8" };
        string cs = "BB-" + to_string(nextId++);
        Flight* f = newFlight(cs, types[rnd(3)], "BlackBox", g.nameOf(s), g.nameOf(r), 60 + rnd(100), 10 + rnd(6), 9, "");
        if (!f) return false;
        cout << "Normal arrival " << cs << " added at " << f->sector << "." << endl; hist.logCommand("ADD_NORMAL", cs, tick); return true;
    }
    bool opAddEmergency() {                                                   // [05]
        cout << "Priority (1 War, 2 Hijack, 5 Fuel, 6 Medical, 7 Weather, 8 Mechanical): "; int p = readInt();
        if (p != 1 && p != 2 && (p < 5 || p > 8)) { wrong("Invalid emergency priority."); return false; }
        int s, r; randomSectorAndRunway(s, r);
        string cs = (p == 1 ? "NA-" : "BB-") + to_string(nextId++);
        Flight* f = newFlight(cs, p == 1 ? "MiG-21" : "Airbus A320neo", p == 1 ? "NullAir" : "BlackBox", g.nameOf(s), g.nameOf(r), 100, 9, p, "Dangling Jet");
        if (!f) return false;
        cout << "Emergency " << PRIO_NAME[p] << " flight " << cs << " added at " << f->sector << "." << endl; hist.logCommand("ADD_EMERGENCY", cs, tick); return true;
    }
    // [06] literal manual rule: the normal queue is served first, the heap when the queue is empty
    bool opProcessNext() {
        Flight* f = nullptr; bool fromQueue = false;
        if (!emerg.isEmptyNormal()) { f = emerg.frontNormal(); fromQueue = true; }
        else if (!emerg.isEmptyHeap()) f = emerg.peekMin();
        if (!f) { wrong("No pending arrivals."); return false; }
        if (f->priority <= 2) { wrong(f->callsign + " is a threat: use Intercept (09)."); return false; }
        int s = g.indexOf(f->sector), r = g.indexOf(f->runway);
        if (f->priority >= 5 && f->priority <= 8 && f->runway != "Runway 09" && f->runway != "Runway 12") {
            int er = route.nearestEmergencyRunway(s);                         // emergencies need runway 09 or 12
            if (er >= 0) { r = er; f->runway = g.nameOf(er); }
        }
        Route rt = route.findFastestRoute(s, r);
        if (rt.len < 2) { wrong(f->callsign + " cannot reach " + f->runway + "."); return false; }
        if (fromQueue) emerg.dequeueNormal(); else emerg.extractMin();
        f->cleared = true; storeRoute(f, rt);
        cout << "CRO: \"" << f->callsign << ", cleared for landing " << f->runway << ", vector " << g.nameOf(rt.path[1]) << ".\"" << endl;
        cout << f->callsign << ": \"Wilco.\"" << endl; hist.logCommand("PROCESS_LANDING", f->callsign, tick); return true;
    }
    // [07] Clear Flight for Runway: the player picks the runway; a path must exist
    bool opClear() {
        Flight* f = askFlight(); if (!f) return false;
        int r = askRunway(); if (r < 0) return false;
        if (f->priority == 2 && !f->handled) { wrong("Hijack on " + f->callsign + " must be intercepted first (09)."); return false; }
        Route rt = route.findFastestRoute(g.indexOf(f->sector), r);
        if (rt.len < 2) { wrong(f->callsign + " cannot reach " + g.nameOf(r) + "."); return false; }
        Snap b = cap(f), ex[8]; int nex = 0, delta = 0;
        if (f->priority == 1 && !f->handled) delta = resolveThreat(f, ex, nex);   // a war aircraft cleared out counts as handled
        f->runway = g.nameOf(r); f->cleared = true; dispatch(f); storeRoute(f, rt);
        cout << "CRO: \"" << f->callsign << ", cleared for landing " << f->runway << ", vector " << g.nameOf(rt.path[1]) << ".\"" << endl;
        cout << f->callsign << ": \"Wilco, cleared " << f->runway << ", " << f->callsign << ".\"" << endl;
        b.delta = delta; commitSnap(b, ex, nex); hist.logCommand("CLEAR " + f->runway, f->callsign, tick); return true;
    }
    // [08] Reroute: change the planned runway/route of a flight (also the way out of a blocked corridor)
    bool opReroute() {
        Flight* f = askFlight(); if (!f) return false;
        int r = askRunway(); if (r < 0) return false;
        Route rt = route.findFastestRoute(g.indexOf(f->sector), r);
        if (rt.len < 2) { wrong(f->callsign + " cannot reach " + g.nameOf(r) + "."); return false; }
        if (f->runway == g.nameOf(r) && !routeBlocked(f)) { wrong(f->callsign + " is already assigned to " + f->runway + "."); return false; }
        Snap b = cap(f);
        f->runway = g.nameOf(r); storeRoute(f, rt);                            // new plan from the flight's current sector
        if (f->priority == 7 && !f->handled) { f->handled = true; resolved++; cout << "Weather diversion handled." << endl; }
        cout << "CRO: \"Roger " << f->callsign << ", vector to " << f->runway << ".\"" << endl << f->callsign << ": \"Wilco.\"" << endl;
        hist.pushSnapshot(b); hist.logCommand("REROUTE " + f->runway, f->callsign, tick); return true;
    }
    bool opIntercept() {                                                       // [09]
        Flight* f = askFlight(); if (!f) return false;
        if (f->priority > 2 || f->handled) { wrong(f->callsign + " is not an active war/hijack threat."); return false; }
        Snap b = cap(f), ex[8]; int nex = 0; b.delta = resolveThreat(f, ex, nex);
        commitSnap(b, ex, nex); hist.logCommand("INTERCEPT", f->callsign, tick); return true;
    }
    bool opEscalate() {                                                        // [10] raise urgency (lower number), deadline restarts
        Flight* f = askFlight(); if (!f) return false;
        if (f->priority < 6 || f->handled) { wrong(f->callsign + " cannot be escalated further."); return false; }
        Snap b = cap(f);
        f->priority--; f->window = windowFor(f->priority, f->threat); f->arrivalTick = tick; dispatch(f);
        cout << f->callsign << " priority raised to " << PRIO_NAME[f->priority] << "." << endl;
        hist.pushSnapshot(b); hist.logCommand("ESCALATE", f->callsign, tick); return true;
    }
    bool opCounterCyber() {                                                    // [11]
        int idx[5], n = 0;
        for (int i = 0; i < 5; i++) if (cy[i].used && !cy[i].countered) idx[n++] = i;
        if (n == 0) { wrong("No active cyber alert."); return false; }
        for (int i = 0; i < n; i++) cout << "  [" << i + 1 << "] " << cy[idx[i]].group << " at " << cy[idx[i]].sector << endl;
        cout << "Alert number: "; int k = readInt();
        if (k < 1 || k > n) { wrong("Invalid alert number."); return false; }
        int a = idx[k - 1]; Snap b = capCyber(a); b.delta = 15;
        cy[a].countered = true; setCut(cy[a], false);                          // countering also restores a disabled corridor
        cout << "CRO: \"Counter-cyber protocol engaged on " << cy[a].sector << ".\" Alert resolved." << endl;
        resolved++; addCred(15); hist.pushSnapshot(b); hist.logCommand("COUNTER_CYBER", cy[a].group, tick); return true;
    }
    bool opUndo() { if (!applyGroup(true)) return false; hist.displayLastCommand(); return true; }   // [12]
    bool opRedo() { return applyGroup(false); }                                                      // [25]
    bool opBFS() { int s = askSector(); if (s < 0) return false; radar.bfsFrom(s); radar.withinHops(0, 2); return true; }   // [17]
    bool opDFS() {                                                             // [18]
        int s = askSector(); if (s < 0) return false;
        radar.dfsFrom(s);
        int a = g.indexOf("Alpha Tree"), r9 = g.indexOf("Runway 09"), rz = g.indexOf("Restricted Zone");
        if (a >= 0 && r9 >= 0) cout << "Runway 09 reachable from Alpha Tree? " << (radar.isReachable(a, r9) ? "YES" : "NO") << endl;
        for (int i = 0; i < 8; i++) if (ms[i].used && !ms[i].found && !ms[i].expired && rz >= 0) {
            int si = g.indexOf(ms[i].sector);                                  // FIX: never pass -1 into the graph
            if (si >= 0) cout << "Path from " << ms[i].name << " last sector (" << ms[i].sector << ") to Restricted Zone? " << (radar.isReachable(si, rz) ? "YES" : "NO") << endl;
        }
        return true;
    }
    bool opMissing() {                                                         // [19]
        int idx[8], n = 0;
        for (int i = 0; i < 8; i++) if (ms[i].used && !ms[i].found && !ms[i].expired) idx[n++] = i;
        if (n == 0) { wrong("No missing flights to search for."); return false; }
        for (int i = 0; i < n; i++) cout << "  [" << i + 1 << "] " << ms[idx[i]].name << " last seen " << ms[idx[i]].sector << " (needs cred " << ms[idx[i]].cred << ")" << endl;
        cout << "Flight number: "; int k = readInt();
        if (k < 1 || k > n) { wrong("Invalid selection."); return false; }
        Missing& m = ms[idx[k - 1]];
        if (cred < m.cred) { wrong("Credibility " + to_string(cred) + " is below required " + to_string(m.cred) + "."); return false; }
        int si = g.indexOf(m.sector);
        if (si < 0) { wrong("Unknown last known sector " + m.sector + "."); return false; }   // FIX: guard against index -1
        cout << "Last known sector: " << m.sector << endl << "Running BFS from Control Tower..." << endl;
        if (radar.searchMissingFlight(si)) {
            m.found = true; foundCnt++; resolved++;
            cout << "Flight " << m.name << " located." << endl;
            if (m.sector == "Restricted Zone") cout << "ALARM: found inside the Restricted Zone - hijack-style alarm raised!" << endl;
            addCred(20);
        }
        else cout << "No path found (corridor disabled?). Flight still missing." << endl;
        hist.logCommand("SEARCH_MISSING", m.name, tick); return true;
    }
    bool opRoute() {                                                           // [20] Dijkstra on demand
        cout << "Source sector:" << endl; int s = askSector(); if (s < 0) return false;
        int r = askRunway(); if (r < 0) return false;
        route.printRoute(route.findFastestRoute(s, r));
        int ne = route.nearestEmergencyRunway(s);
        if (ne >= 0) { cout << "Nearest emergency runway from here: " << g.nameOf(ne) << endl; route.printRoute(route.findFastestRoute(s, ne)); }
        hist.logCommand("ROUTE", g.nameOf(s), tick); return true;
    }
    bool opMST() { mst.computeMST(); mst.displayMST(); mst.verifyConnectivity(); hist.logCommand("MST", "-", tick); return true; }   // [21]
    void opCompare() {                                                         // [22] Module 5 demo: sorted input into BST and AVL
        BSTflight tb; AVLflight ta; Flight d[15];
        for (int i = 0; i < 15; i++) { d[i].callsign = string("AA-") + (i + 1 < 10 ? "0" : "") + to_string(i + 1); tb.insert(&d[i]); ta.insert(&d[i]); }
        cout << "15 sorted callsigns (AA-01..AA-15): BST height = " << tb.height() << " | AVL height = " << ta.height() << endl;
        cout << "Live trees now: BST height = " << bst.height() << " | AVL height = " << avl.height() << endl;
    }
    bool act(int c) {
        switch (c) {
        case 1: return opRegisterAircraft();
        case 2: return opRegisterCrew();
        case 3: return opSearch();
        case 4: return opAddNormal();
        case 5: return opAddEmergency();
        case 6: return opProcessNext();
        case 7: return opClear();
        case 8: return opReroute();
        case 9: return opIntercept();
        case 10: return opEscalate();
        case 11: return opCounterCyber();
        case 12: return opUndo();
        case 13: displayPending(); return true;
        case 14: reg.displayAllCrew(); return true;
        case 15: reg.displayAllFlights(); reg.displayStats(); cout << "Manifest (BST in-order):" << endl; bst.inorderTraversal(); return true;
        case 16: g.displayAdjacencyList(); g.displayAdjacencyMatrix(); return true;
        case 17: return opBFS();
        case 18: return opDFS();
        case 19: return opMissing();
        case 20: return opRoute();
        case 21: return opMST();
        case 22: opCompare(); return true;
        case 25: return opRedo();
        }
        return false;
    }

    // ---------- startup ----------
    string askName() {
        string n, junk; getline(cin, junk);            // discard the rest of the main-menu line
        while (true) {
            cout << "Enter CRO name (no spaces - use _ or . instead of a space): ";
            if (!getline(cin, n)) exit(0);
            if (!n.empty() && n[n.size() - 1] == '\r') n.erase(n.size() - 1);
            if (n.empty()) { cout << "[ATC Error] Name cannot be empty." << endl; continue; }
            if (n.find(' ') != string::npos) { cout << "[ATC Error] Please use _ or . instead of spaces." << endl; continue; }
            if (n.find('|') != string::npos) { cout << "[ATC Error] The character | is not allowed in a name." << endl; continue; }   // FIX: '|' separates leaderboard fields
            return n;
        }
    }
    // FIX: keep exactly ONE "Last CRO to play:" line in about.txt instead of appending a new one every game
    void updateAbout() {
        string keep, line;
        {
            ifstream a("about.txt"); if (!a) return;
            while (getline(a, line)) if (line.compare(0, 17, "Last CRO to play:") != 0) keep += line + "\n";
        }
        ofstream o("about.txt");
        o << keep << "Last CRO to play: " << cro << endl;
    }
    void loadRules() {                                 // rules.txt: first line "maxTicks startCredibility", rest is text
        ifstream in("rules.txt"); int t = 0, c = 0;
        if (!(in >> t >> c) || t <= 0 || c <= 0) { t = 30; c = 100; cout << "[ATC Error] rules.txt missing or corrupt - using defaults (30 ticks, 100 credibility)." << endl; }
        else printFile("rules.txt", 1);
        maxTicks = t; cred = c;
        cout << "Maximum ticks: " << maxTicks << " | Starting credibility: " << cred << endl;
    }
    void shuffleScenario() {      // randomise WHEN events happen (swap tick slots); all WAR aircraft share one tick (furball)
        for (int i = nev - 1; i > 0; i--) { int j = rnd(i + 1); int t = ev[i].tick; ev[i].tick = ev[j].tick; ev[j].tick = t; }
        int wt = -1;
        for (int i = 0; i < nev; i++) if (ev[i].type == "WAR") { if (wt < 0) wt = ev[i].tick; else ev[i].tick = wt; }
    }
    void endScreen() {
        cout << endl; box(won ? "                    YOU WIN" : "                    YOU LOSE");
        cout << "  CRO: " << cro << endl << "  Final Credibility: " << cred << endl << "  Ticks Used: " << tick << endl << "  Flights Landed Safely: " << landed << endl;
        cout << "  Emergencies Resolved: " << resolved << endl << "  Crashes: " << crashes << "  Hijacks: " << hijacks << "  Breaches: " << breaches << endl;
        cout << "  Missing Found: " << foundCnt << "  War Countered: " << warCnt << endl;
        if (!won) cout << "  Failure cause: " << cause << endl;
        hist.displayHistory(5);
        lb.saveResult(cro, won ? "WIN" : "LOSE", cred, tick, crashes, hijacks, breaches);
    }

public:
    GameEngine() : radar(g), route(g), mst(g) {
        nev = 0; tick = 1; maxTicks = 30; cred = 100; actions = 2; nextId = 950;
        landed = resolved = crashes = hijacks = breaches = foundCnt = warCnt = 0; over = won = false;
        for (int i = 0; i < 5; i++) cy[i].used = false;
        for (int i = 0; i < 8; i++) ms[i].used = false;
    }
    // the main game loop
    void play() {
        cro = askName();
        loadRules();
        updateAbout();                                                                                // keeps a single "Last CRO" line
        if (!lb.loadAirspace("airspace.txt", g)) return;
        lb.loadFlights("flights.txt", reg, g); lb.loadCrew("crew.txt", reg);
        nev = lb.loadScenario("scenario.txt", ev, 60); shuffleScenario();
        for (Flight* f = reg.head; f; f = f->next) { bst.insert(f); avl.insert(f); dispatch(f); planRoute(f); }
        cout << "Loading scenario... " << reg.count << " flights active. " << maxTicks << " ticks to survive." << endl;
        while (!over) {
            for (int i = 0; i < nev; i++) if (!ev[i].used && ev[i].tick == tick) spawnEvent(ev[i]);   // 1) events of this tick
            actions = 2;                                                                              // 2 fresh actions BEFORE the screen is drawn
            displayState(); printFile("gamemenu.txt");                                                // 2) show the radar + menu
            bool endTurn = false;
            while (!endTurn && !over) {                                                               // 3) player turn (2 actions)
                cout << "Choice: "; int c = readInt();
                if (c < 1 || c > 25) { wrong("Invalid menu choice."); continue; }
                if (c == 23) { cout << "[End Turn - advancing to next tick]" << endl; endTurn = true; continue; }
                if (c == 24) { lose("Player exited to main menu"); continue; }
                bool freeAct = (c == 13 || c == 14 || c == 15 || c == 16 || c == 22);                 // looking is free
                int cost = freeAct ? 0 : 1;
                if (!freeAct && towerDegraded() && (c == 6 || c == 7 || c == 8 || c == 20)) cost = 2; // degraded tower: routing costs 2
                if (cost > actions) { cout << "[ATC Error] Not enough actions left this turn (need " << cost << ")." << endl; continue; }
                if (act(c) && cost > 0) { actions -= cost; cout << "(Actions left: " << actions << ")" << endl; }
                if (actions <= 0) endTurn = true;
            }
            if (over) break;
            advance();                                                                                // 4) the world moves
            if (over) break;
            if (tick >= maxTicks) { won = true; break; }                                              // 5) survived every tick
            tick++;
        }
        endScreen();
    }
};

// =====================================================================
//   Main menu (entry point)
//  Optional: pass a number on the command line to get a repeatable game
//  (same random seed), e.g.  ./mayday 42
// =====================================================================
int main(int argc, char** argv) {
    seedValue = (argc > 1) ? (unsigned long)atol(argv[1]) : (unsigned long)time(0);
    while (true) {
        cout << endl << "======= MayDay-404 =======" << endl << "======= MAIN MENU =======" << endl;
        cout << "[1] New Game" << endl << "[2] View Leader Board" << endl << "[3] About" << endl << "[4] Rules" << endl << "[5] Exit" << endl;
        cout << "==========================" << endl << "Choice: ";
        int c = readInt();
        if (c == 1) { GameEngine ge; ge.play(); }
        else if (c == 2) { LeaderBoard lb; lb.displayLeaderboard(); }
        else if (c == 3) printFile("about.txt");
        else if (c == 4) printFile("rules.txt", 1);
        else if (c == 5) { cout << "Thank you for playing MayDay-404!" << endl; break; }
        else cout << "[ATC Error] Invalid menu choice." << endl;
    }
    return 0;
}
