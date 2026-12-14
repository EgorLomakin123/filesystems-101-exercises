#include <solution.h>
#include <stdlib.h>
#include <stdbool.h>
#include <fs_malloc.h>

struct node {
	int cur_size;
	bool is_leaf;
	int *values;
	struct btree **childs;
};

struct btree {
	/* implement me */
	unsigned int max_size;
	struct node* root;
};

struct corr_result {
	bool changed;
	struct node* new_node;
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
	int L = t->max_size / 2;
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
	struct node *new_root = node_alloc(t->max_size / 2, false);
	new_root->values[0] = result.pushed_value;
	new_root->childs[0] = t->root;
	new_root->childs[1] = result.new_node;
	new_root->cur_size = 1;
	t->root = new_root;
}

void btree_delete(struct btree *t, int x)
{
	(void) t;
	(void) x;
}

bool btree_contains(struct btree *t, int x)
{
	(void) t;
	(void) x;

	return false;
}

struct btree_iter
{
};

struct btree_iter* btree_iter_start(struct btree *t)
{
	(void) t;

	return NULL;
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
