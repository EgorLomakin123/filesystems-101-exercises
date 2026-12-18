#include <solution.h>
#include <stdlib.h>
#include <stdbool.h>
#include <fs_malloc.h>

struct node {
	int cur_size;
	bool is_leaf;
	int *values;
	struct node **childs;
};

struct btree {
	/* implement me */
	unsigned int max_size;
	unsigned int min_size;
	struct node *root;
};

struct corr_result {
	bool changed;
	struct node *new_node;
	int pushed_value;
};

struct node* node_alloc(unsigned int L, bool is_leaf)
{
	struct node n;
	n.cur_size = 0;
	n.is_leaf = is_leaf;
	n.values = fs_xzalloc(sizeof(int) * (2 * L + 1));
	if (!is_leaf) {
		n.childs = fs_xzalloc(sizeof(struct btree*) * (2 * L + 2));
	}
	return &n;
}

struct btree* btree_alloc(unsigned int L)
{
	struct btree tree;
	tree.max_size = L * 2;
	tree.root = node_alloc(L, true);
	tree.min_size = L;
	return &tree;
}


void node_free(struct node *n)
{
	if (n == NULL) {
		return;
	}
	if (!n->is_leaf) {
		for (int i = 0; i <= n->cur_size; i++) {
			node_free(n->childs[i]);
		}
		fs_xfree(n->childs);
	}
	fs_xfree(n->values);
	fs_xfree(n);
}

void btree_free(struct btree *t)
{
	node_free(t->root);
	fs_xfree(t);
}

struct corr_result node_check_correctness(struct btree *t, struct node* n)
{
	struct corr_result result;
	if (n->cur_size <= t->max_size) {
		result.changed = false;
		result.new_node = NULL;
		result.pushed_value = 0;
		return result;
	}
	int L = t->min_size;
	result.changed = true;
	result.pushed_value = n->values[L];

	struct node *new_node = node_alloc(L, n->is_leaf);
	for (int i = L + 1; i < n->cur_size; i++) {
		new_node->values[i - L - 1] = n->values[i];
		new_node->cur_size++;
		new_node->childs[i - L - 1] = n->childs[i];
		n->childs[i] = NULL;
		n->values[i] = NULL;
	}
	new_node->childs[L] = n->childs[t->max_size + 1];
	n->childs[t->max_size + 1] = NULL;
	n->cur_size = L;

	result.new_node = new_node;
	return result;
	
}

struct corr_result node_insert(struct btree *t, struct node* n, int value) {
	if (n->is_leaf) {
		int tmp = value;
		for (int i = 0; i < n->cur_size; i++) {
			int cur_value = n->values[i];
			if (tmp < cur_value) {
				n->values[i] = tmp;
				tmp = cur_value;
			}
		}
		n->values[n->cur_size] = tmp;
		n->cur_size++;
		return node_check_correctness(t, n);
	}

	int r = 0;
	while (n->values[r] < value && r < n->cur_size) {
		r++;
	}
	struct corr_result result = node_insert(t, n->childs[r], value);
	if (!result.changed) {
		return result;
	}
	int tmp_value = result.pushed_value;
	struct node *tmp_node = result.new_node;
	for (int i = r; i < n->cur_size; i++) {
		int cur_value = n->values[i];
		struct node *cur_child = n->childs[i + 1];
		n->values[i] = tmp_value;
		tmp_value = cur_value;
		n->childs[i + 1] = tmp_node;
		tmp_node = cur_child;
	}
	n->values[n->cur_size] = tmp_value;
	n->childs[n->cur_size + 1] = tmp_node;
	n->cur_size++;
	return node_check_correctness(t, n);
}

void btree_insert(struct btree *t, int x)
{
	struct corr_result result = node_insert(t, t->root, x);
	if (!result.changed) {
		return;
	}
	struct node *new_root = node_alloc(t->min_size, false);
	new_root->values[0] = result.pushed_value;
	new_root->childs[0] = t->root;
	new_root->childs[1] = result.new_node;
	new_root->cur_size = 1;
	t->root = new_root;
}

// guaranteed that n->cur_size > 0
static void node_pop_last(struct node *n, int *popped_value, struct node **popped_right_child) {
	*popped_value = n->values[n->cur_size - 1];
	*popped_right_child = n->childs[n->cur_size];
	n->values[n->cur_size - 1] = NULL;
	n->childs[n->cur_size] = NULL;
	n->cur_size--;
}

static void node_pop_first(struct node *n, int *popped_value, struct node **popped_left_child) {
	*popped_value = n->values[0];
	*popped_left_child = n->childs[0];
	for (int i=0; i< n->cur_size - 1; i++) {
		n->values[i] = n->values[i + 1];
		n->childs[i] = n->childs[i + 1];
	}
	n->values[n->cur_size - 1] = NULL;
	n->childs[n->cur_size] = NULL;
	n->cur_size--;
}

// run only if left_child->cur_size == t->min_size-1 && right_child->cur_size > t->min_size or
// if left_child->cur_size > t->min_size && right_child->cur_size == t->min_size - 1
static void rebalance_neighbours(struct btree *t, struct node *left_child, struct node *right_child, int *value)
{
	if (left_child->cur_size > t->min_size && right_child->cur_size < t->min_size) {
		int popped_value;
		struct node *popped_right_child;
		node_pop_last(left_child, &popped_value, &popped_right_child);
		for (int i=0; i< right_child->cur_size; i++) {
			right_child->values[i + 1] = right_child->values[i];
			right_child->childs[i + 1] = right_child->childs[i];
		}
		right_child->values[0] = *value;
		right_child->childs[0] = popped_right_child;
		right_child->cur_size++;
		value = &popped_value;
		return;
	}
	if (right_child->cur_size > t->min_size && left_child->cur_size < t->min_size) {
		int popped_value;
		struct node *popped_left_child;
		node_pop_first(right_child, &popped_value, &popped_left_child);
		left_child->values[left_child->cur_size] = *value;
		left_child->childs[left_child->cur_size + 1] = popped_left_child;
		left_child->cur_size++;
		value = &popped_value;
		return;
	}
}

static void merge_neighbours(struct node *left_child, struct node *right_child) {
	for (int i=left_child->cur_size; i< left_child->cur_size + right_child->cur_size; i++) {
		left_child->values[i] = right_child->values[i - left_child->cur_size];
		left_child->childs[i + 1] = right_child->childs[i - left_child->cur_size + 1];
		left_child->cur_size++;
	}
	node_free(right_child);
}

// guaranteed that all nodes except given are correct
static void normalize_child(struct btree *t, struct node *n, int child_ind) {
	if (n->childs[child_ind]->cur_size >= t->min_size) {
		return;
	}

	if (child_ind == n->cur_size) {
		child_ind--;
	}
	struct node *left_child = n->childs[child_ind];
	struct node *right_child = n->childs[child_ind + 1];
	if (right_child->cur_size + left_child->cur_size > t->max_size) {
		rebalance_neighbours(t, left_child, right_child, &n->values[child_ind]);
		return;
	}
	left_child->values[left_child->cur_size] = n->values[child_ind];
	left_child->childs[left_child->cur_size + 1] = right_child->childs[0];
	left_child->cur_size++;
	merge_neighbours(left_child, right_child);
	for (int i=child_ind; i < n->cur_size-1; i++) {
		n->values[i] = n->values[i + 1];
		n->childs[i+1] = n->childs[i + 2];
	}
	n->values[n->cur_size-1] == NULL;
	n->childs[n->cur_size] == NULL;
	n->cur_size--;
	return;
}

static int subtree_pop_maximal(struct btree *t, struct node *n) {
	int popped_value;
	if (n->is_leaf) {
		popped_value = n->values[n->cur_size - 1];
		n->values[n->cur_size - 1] = NULL;
		n->cur_size--;
		return popped_value;
	}
	popped_value = subtree_pop_maximal(t, n->childs[n->cur_size]);
	normalize_child(t, n, n->cur_size - 1);
	return popped_value;	
}

static void node_delete(struct btree *t, struct node *n, int x)
{
	if (n == NULL) {
		return;
	}
	bool found = false;
	int first_bigger_ind = 0;
	for (; first_bigger_ind < n->cur_size; first_bigger_ind++) {
		if (n->values[first_bigger_ind] >= x) {
			found = true;
			break;
		}
	}
	
	if (!found) {
		node_delete(t, n->childs[n->cur_size], x);
		normalize_child(t, n, n->cur_size);
		return;
	}
	struct node *left_child = n->childs[first_bigger_ind];
	if (n->values[first_bigger_ind] > x) {
		node_delete(t, left_child, x);
		normalize_child(t, n, first_bigger_ind);
		return;
	}
	if (n->is_leaf) {
		for (int i = first_bigger_ind; i < n->cur_size - 1; i++) {
			n->values[i] = n->values[i + 1];
		}
		n->cur_size--;
		return;
	}

	int new_value = subtree_pop_maximal(t, left_child);
	n->values[first_bigger_ind] = new_value;
	normalize_child(t, n, first_bigger_ind);
}

void btree_delete(struct btree *t, int x)
{
	struct node *root = t->root;
	node_delete(t, root, x);
	if (root->cur_size == 0) {
		t->root = root->childs[0];
		node_free(root);
	}
}

static bool node_contains(struct node *n, int x) {
	if (n == NULL) {
		return false;
	}
	bool found = false;
	int i = 0;
	for (;i < n->cur_size; i++) {
		if (n->values[i] >= x) {
			found = true;
			break;
		}
	}
	if (!found) {
		return node_contains(n->childs[n->cur_size], x);
	}
	if (n->values[i] == x) {
		return true;
	}
	return node_contains(n->childs[i], x);
}

bool btree_contains(struct btree *t, int x)
{
	struct node *root = t->root;
	return node_contains(root, x);
}

struct btree_iter
{
	struct node *nodes;
	int *indxes;
	int cur_depth;
};

struct btree_iter* btree_iter_start(struct btree *t)
{
	int depth = 0;
	
}

void btree_iter_end(struct btree_iter *i)
{
	(void) i;
}

bool btree_iter_next(struct btree_iter *i, int *x)
{
	(void) i;
	(void) x;

	return false;
}
