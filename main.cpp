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
inline int windowFor(int p) {
    if (p == 1) return 2;                  // war
    if (p == 2) return 3;                  // hijack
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


// =====================================================================
//  PERSON 2 | MODULE 6 : SpaceGraph
//  The airspace. Sectors (and runways) are VERTICES, corridors are
//  undirected EDGES whose weight is the travel time in ticks.
//  Stored twice: adjacency list (fast neighbour walk for BFS/DFS) and
//  adjacency matrix (fast weight lookup for Dijkstra / Kruskal).
//  Both are always kept in sync, also when a cyber attack cuts a corridor.
// =====================================================================

class SpaceGraph {
public:
    struct Edge { int to, w; Edge* next; };
private:
    string names[MAX_V]; Edge* adj[MAX_V]; int** mat; int n;
    void dropEdge(int a, int b) {       // delete the edge a->b from a's list
        Edge* p = nullptr, * c = adj[a];
        while (c && c->to != b) { p = c; c = c->next; }
        if (!c) return;
        if (p) p->next = c->next; else adj[a] = c->next;
        delete c;
    }
public:
    SpaceGraph() {
        n = 0; mat = new int* [MAX_V];
        for (int i = 0; i < MAX_V; i++) { mat[i] = new int[MAX_V](); adj[i] = nullptr; }
    }
    ~SpaceGraph() {
        for (int i = 0; i < MAX_V; i++) { while (adj[i]) { Edge* e = adj[i]; adj[i] = e->next; delete e; } delete[] mat[i]; }
        delete[] mat;
    }
    int addSector(const string& name) { names[n] = name; return n++; }
    void addCorridor(int a, int b, int w) {      // undirected: add both directions in both structures
        adj[a] = new Edge{ b, w, adj[a] }; adj[b] = new Edge{ a, w, adj[b] };
        mat[a][b] = mat[b][a] = w;
    }
    void removeCorridor(int a, int b) { dropEdge(a, b); dropEdge(b, a); mat[a][b] = mat[b][a] = 0; }
    int getWeight(int a, int b) { return mat[a][b]; }          // 0 = no corridor
    int getSectorCount() { return n; }
    string nameOf(int i) { return names[i]; }
    int indexOf(const string& name) { for (int i = 0; i < n; i++) if (names[i] == name) return i; return -1; }
    bool isRunway(int i) { return names[i].substr(0, 6) == "Runway"; }
    Edge* first(int u) { return adj[u]; }

    void displayAdjacencyList() {
        cout << "--- Adjacency List ---" << endl;
        for (int i = 0; i < n; i++) {
            cout << i << " " << names[i] << " :";
            for (Edge* e = adj[i]; e; e = e->next) cout << " -> " << names[e->to] << "(" << e->w << ")";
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
    void listSectors() { for (int i = 0; i < n; i++) cout << "  [" << i << "] " << names[i] << endl; }
};
// =====================================================================
//  PERSON 2 | MODULE 7 : RadarSweep
//  BFS (uses the Queue template) explores sector by sector in rings;
//  DFS (uses the Stack template) dives deep first.
//  Used for: radar sweep display, "is X reachable from Y", and the
//  missing-flight search (BFS from the Control Tower, index 0).
// =====================================================================

class RadarSweep {
    SpaceGraph& g;
    // BFS core: fills visit order, hop level and parent of every vertex
    int core(int src, int* order, int* lvl, int* par) {
        int n = g.getSectorCount(), cnt = 0; bool seen[MAX_V];
        for (int i = 0; i < n; i++) { seen[i] = false; lvl[i] = -1; par[i] = -1; }
        Queue<int> q; q.push(src); seen[src] = true; lvl[src] = 0;
        while (!q.empty()) {
            int u = q.pop(); order[cnt++] = u;
            for (SpaceGraph::Edge* e = g.first(u); e; e = e->next)
                if (!seen[e->to]) { seen[e->to] = true; lvl[e->to] = lvl[u] + 1; par[e->to] = u; q.push(e->to); }
        }
        return cnt;
    }
public:
    RadarSweep(SpaceGraph& gr) : g(gr) {}

    int bfsFrom(int src) {          // prints level by level, returns number of visited sectors
        int order[MAX_V], lvl[MAX_V], par[MAX_V];
        int cnt = core(src, order, lvl, par), cur = -1;
        cout << "BFS from " << g.nameOf(src) << ":" << endl;
        for (int i = 0; i < cnt; i++) {
            if (lvl[order[i]] != cur) { cur = lvl[order[i]]; cout << endl << "  Level " << cur << ": "; }
            cout << g.nameOf(order[i]) << " | ";
        }
        cout << endl; return cnt;
    }
    void withinHops(int src, int k) {
        int order[MAX_V], lvl[MAX_V], par[MAX_V];
        int cnt = core(src, order, lvl, par);
        cout << "Sectors within " << k << " hops of " << g.nameOf(src) << ": ";
        for (int i = 0; i < cnt; i++) if (lvl[order[i]] <= k) cout << g.nameOf(order[i]) << " | ";
        cout << endl;
    }
    void dfsFrom(int src) {
        bool seen[MAX_V]; int n = g.getSectorCount();
        for (int i = 0; i < n; i++) seen[i] = false;
        Stack<int> st; st.push(src);
        cout << "DFS from " << g.nameOf(src) << ": ";
        while (!st.empty()) {
            int u = st.pop(); if (seen[u]) continue;
            seen[u] = true; cout << g.nameOf(u) << " -> ";
            for (SpaceGraph::Edge* e = g.first(u); e; e = e->next) if (!seen[e->to]) st.push(e->to);
        }
        cout << "END" << endl;
    }
    // cheap yes/no path check (BFS). The engine uses this kind of check; the
    // full Dijkstra is only run when the player asks for it or plans a route.
    bool isReachable(int a, int b) { int o[MAX_V], l[MAX_V], p[MAX_V]; core(a, o, l, p); return l[b] >= 0; }

    // BFS from the Control Tower (index 0) to the last known sector, prints the path
    bool searchMissingFlight(int lastKnown) {
        int o[MAX_V], l[MAX_V], p[MAX_V]; core(0, o, l, p);
        if (l[lastKnown] < 0) return false;
        int path[MAX_V], len = 0;
        for (int v = lastKnown; v != -1; v = p[v]) path[len++] = v;      // walk parents back to the tower
        cout << "Path: ";
        for (int i = len - 1; i >= 0; i--) cout << g.nameOf(path[i]) << (i ? " -> " : "");
        cout << endl; return true;
    }
};
// =====================================================================
//  PERSON 2 | MODULE 8 : RouteFinder
//  Dijkstra's shortest path with our own min-heap (Heap template) and
//  parent tracing to rebuild the route. Weights = corridor travel time.
//
//  DESIGN (option 1 chosen by the team):
//    Dijkstra is NOT run behind the player's back every tick. It runs
//      - once when a flight is created (to give it a planned route),
//      - when the player clears / reroutes a flight (07 / 08),
//      - when the player asks for it (20),
//    so a cyber attack that cuts a corridor really blocks flights until
//    the player reacts.
// =====================================================================

struct Route { int path[MAX_V]; int len; int cost; };     // len < 2 means "no route"

class RouteFinder {
    SpaceGraph& g;
public:
    RouteFinder(SpaceGraph& gr) : g(gr) {}

    Route findFastestRoute(int src, int dest) {
        const int INF = 999999; int n = g.getSectorCount();
        int dist[MAX_V], par[MAX_V]; bool done[MAX_V];
        for (int i = 0; i < n; i++) { dist[i] = INF; par[i] = -1; done[i] = false; }
        Heap<int> h; dist[src] = 0; h.push(0, src);
        while (!h.empty()) {
            int u = h.pop(); if (done[u]) continue;
            done[u] = true;
            for (int v = 0; v < n; v++) {               // edge weights from the adjacency matrix
                int w = g.getWeight(u, v);
                if (w > 0 && !done[v] && dist[u] + w < dist[v]) { dist[v] = dist[u] + w; par[v] = u; h.push(dist[v], v); }
            }
        }
        Route r; r.len = 0; r.cost = -1;
        if (dist[dest] >= INF) return r;                // unreachable (e.g. corridor disabled)
        int tmp[MAX_V], c = 0;
        for (int v = dest; v != -1; v = par[v]) tmp[c++] = v;       // parent tracing, dest -> src
        for (int i = c - 1; i >= 0; i--) r.path[r.len++] = tmp[i];  // reverse into src -> dest
        r.cost = dist[dest]; return r;
    }
    void printRoute(Route r) {
        if (r.len < 2) { cout << "No route available." << endl; return; }
        for (int i = 0; i < r.len; i++) cout << g.nameOf(r.path[i]) << (i < r.len - 1 ? " -> " : "");
        cout << endl << "Total travel time: " << r.cost << " ticks" << endl;
    }
    // nearest EMERGENCY-capable runway (Runway 12 or 09) from a sector, -1 if none reachable
    int nearestEmergencyRunway(int src) {
        int a = g.indexOf("Runway 12"), b = g.indexOf("Runway 09"), best = -1, bc = 999999;
        int c[2] = { a, b };
        for (int i = 0; i < 2; i++) if (c[i] >= 0) { Route r = findFastestRoute(src, c[i]); if (r.len > 1 && r.cost < bc) { bc = r.cost; best = c[i]; } }
        return best;
    }
};

// =====================================================================
//  >>>>>>>>>>>>>>>>>>>>  PERSON 3 STARTS HERE  <<<<<<<<<<<<<<<<<<<<<
//  Integration & Game: Modules 9 (RadarMST), 10 (GameEngine), 11 (LeaderBoard)
//
//  REQUIRES (Person 1's Snap struct must contain the field "chain"):
//      struct Snap { int kind, alertIdx, priority, window, arrival, delta, chain;
//                    string callsign, runway, sector; bool cleared, handled, cut; };
// =====================================================================

// =====================================================================
//  PERSON 3 | MODULE 9 : RadarMST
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
//  PERSON 3 | MODULE 11 : LeaderBoard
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


// BST vs AVL height test: 15 callsigns inserted in sorted order
int main() {
    BSTflight tb;        // plain BST
    AVLflight ta;        // self-balancing AVL
    Flight d[15];        // 15 dummy flights (the trees only store pointers to these)

    for (int i = 0; i < 15; i++) {
        // Zero-padded names: AA-01 ... AA-15
        // (padding matters: without it "AA-10" would sort before "AA-2" as text)
        d[i].callsign = string("AA-") + (i + 1 < 10 ? "0" : "") + to_string(i + 1);
        tb.insert(&d[i]);
        ta.insert(&d[i]);
    }

    cout << "BST height = " << tb.height() << endl;
    cout << "AVL height = " << ta.height() << endl;
    return 0;
}
