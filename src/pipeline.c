#include "arcsync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char *
out_path_for_volume(const arcsync_opts_t *opts, int vol, int nvols)
{
	if (nvols <= 1)
		return arcsync_xstrdup(opts->out);
	{
		const char *out = opts->out;
		const char *dot = strrchr(out, '.');
		if (dot && strcasecmp(dot, ".iso") == 0) {
			size_t n = (size_t)(dot - out);
			char *stem = arcsync_xmalloc(n + 1);
			memcpy(stem, out, n);
			stem[n] = '\0';
			{
				char *p = arcsync_aprintf("%s-%d.iso", stem, vol);
				free(stem);
				return p;
			}
		}
		return arcsync_aprintf("%s-%d.iso", out, vol);
	}
}

/* Volume plan: asset indices per disc, oldest first. */
typedef struct {
	size_t *idx;
	size_t n;
	uint64_t bytes;
} vol_plan_t;

static const arcsync_catalog_t *sort_cat;

static int
cmp_captured(const void *a, const void *b)
{
	time_t ta = sort_cat->assets[*(const size_t *)a].captured;
	time_t tb = sort_cat->assets[*(const size_t *)b].captured;
	if (ta != tb)
		return ta < tb ? -1 : 1;
	return *(const size_t *)a < *(const size_t *)b ? -1 : 1;
}

static void
free_plans(vol_plan_t *plans, int n)
{
	int v;
	if (!plans)
		return;
	for (v = 0; v < n; v++)
		free(plans[v].idx);
	free(plans);
}

/*
 * Greedy oldest-first fill. budget is per-disc payload for media files (the
 * set-wide index reserve is already subtracted). Returns 5 if one file alone
 * exceeds the budget (*largest says how big).
 */
static int
plan_volumes(const arcsync_catalog_t *cat, uint64_t budget, vol_plan_t **out_plans,
    int *out_n, uint64_t *largest)
{
	size_t i, *order;
	uint64_t used = 0;
	vol_plan_t *plans;
	int n = 1;

	*largest = 0;
	order = arcsync_xmalloc((cat->n_assets ? cat->n_assets : 1) * sizeof(size_t));
	for (i = 0; i < cat->n_assets; i++)
		order[i] = i;
	sort_cat = cat;
	qsort(order, cat->n_assets, sizeof(size_t), cmp_captured);

	plans = arcsync_xmalloc(sizeof(*plans));
	memset(plans, 0, sizeof(*plans));
	plans[0].idx = order;
	for (i = 0; i < cat->n_assets; i++) {
		size_t ai = order[i];
		uint64_t b = cat->assets[ai].bytes;
		if (b > *largest)
			*largest = b;
		if (b > budget) {
			free(order);
			free(plans);
			return 5;
		}
		if (used + b > budget && plans[n - 1].n > 0) {
			vol_plan_t *np = realloc(plans, (size_t)(n + 1) * sizeof(*plans));
			if (!np)
				abort();
			plans = np;
			memset(&plans[n], 0, sizeof(*plans));
			/* each disc's idx points into the shared order array */
			plans[n].idx = order + i;
			n++;
			used = 0;
		}
		plans[n - 1].n++;
		plans[n - 1].bytes += b;
		used += b;
	}
	/* give every disc its own copy so free_plans can free uniformly */
	for (i = 0; i < (size_t)n; i++) {
		size_t *own = arcsync_xmalloc((plans[i].n ? plans[i].n : 1) * sizeof(size_t));
		memcpy(own, plans[i].idx, plans[i].n * sizeof(size_t));
		plans[i].idx = own;
	}
	free(order);
	*out_plans = plans;
	*out_n = n;
	return 0;
}

/* Bytes every disc must hold besides media: whole-set thumbs + HTML. */
static uint64_t
index_reserve(const arcsync_catalog_t *cat, uint64_t thumb_bytes)
{
	return thumb_bytes + (uint64_t)cat->n_assets * 512 + 512 * 1024;
}

static void
catalog_from_plan(const arcsync_catalog_t *src, const vol_plan_t *plan, arcsync_catalog_t *dst)
{
	size_t i, j;
	arcsync_catalog_init(dst);
	for (i = 0; i < plan->n; i++) {
		arcsync_asset_t *a = arcsync_catalog_add_asset(dst);
		const arcsync_asset_t *s = &src->assets[plan->idx[i]];
		*a = *s;
		/* shallow copy pointers — do not free via catalog_free on dst */
		a->id = s->id;
		a->src_path = s->src_path;
		a->orig_name = s->orig_name;
		a->album_title = s->album_title;
		a->rel_album = s->rel_album;
		a->dest_rel = s->dest_rel;
		a->thumb_rel = s->thumb_rel;
		if (a->kind == ARCSYNC_KIND_PHOTO)
			dst->n_photos++;
		else if (a->kind == ARCSYNC_KIND_VIDEO)
			dst->n_videos++;
		dst->total_bytes += a->bytes;
	}
	/* rebuild albums for this volume */
	for (i = 0; i < src->n_albums; i++) {
		const arcsync_album_t *sa = &src->albums[i];
		arcsync_album_t *da = NULL;
		for (j = 0; j < sa->n_assets; j++) {
			size_t want = sa->asset_idx[j];
			size_t k;
			int found = -1;
			for (k = 0; k < plan->n; k++) {
				if (plan->idx[k] == want) {
					found = (int)k;
					break;
				}
			}
			if (found < 0)
				continue;
			if (!da)
				da = arcsync_catalog_find_or_add_album(dst, sa->title, sa->slug, sa->parent_slug);
			arcsync_album_add_asset(da, (size_t)found);
		}
	}
}

static void
catalog_from_plan_free_shallow(arcsync_catalog_t *dst)
{
	size_t i;
	/* assets point into parent — only free album index arrays and album strings we strdup'd */
	for (i = 0; i < dst->n_albums; i++) {
		free(dst->albums[i].title);
		free(dst->albums[i].slug);
		free(dst->albums[i].parent_slug);
		free(dst->albums[i].asset_idx);
	}
	free(dst->albums);
	free(dst->assets);
	memset(dst, 0, sizeof(*dst));
}

static char *
volume_root(const arcsync_opts_t *opts, int vol, int nvols)
{
	if (nvols <= 1)
		return arcsync_xstrdup(opts->out_dir);
	return arcsync_aprintf("%s/disc-%d", opts->out_dir, vol);
}

static int
exists_under(const char *root, const char *rel)
{
	char p[4096];
	struct stat sb;
	if (!rel || arcsync_path_join(p, sizeof(p), root, rel) != 0)
		return 0;
	return stat(p, &sb) == 0;
}

/* --out-dir never overwrites: fail before writing if any target exists. */
static int
outdir_preflight(const char *root, const arcsync_catalog_t *sub,
    const arcsync_catalog_t *set, int nvols)
{
	static const char *fixed[] = {
		"index.html", "open-me.html", "set.html", "set.tsv", "README.txt",
		"autorun.inf", "css/style.css", "albums/index.html",
		"by-date/index.html", "manifest.tsv", "missing.txt", NULL
	};
	const char *hit = NULL;
	char rel[1024];
	struct stat sb;
	size_t i;

	if (stat(root, &sb) == 0 && !S_ISDIR(sb.st_mode)) {
		fprintf(stderr, "arcsync: --out-dir %s is not a directory\n", root);
		return 4;
	}
	for (i = 0; !hit && fixed[i]; i++)
		if (exists_under(root, fixed[i]))
			hit = fixed[i];
	for (i = 0; !hit && i < sub->n_assets; i++)
		if (!sub->assets[i].missing && exists_under(root, sub->assets[i].dest_rel))
			hit = sub->assets[i].dest_rel;
	for (i = 0; !hit && i < set->n_assets; i++)
		if ((nvols > 1 || set == sub) && exists_under(root, set->assets[i].thumb_rel))
			hit = set->assets[i].thumb_rel;
	for (i = 0; !hit && i < sub->n_albums; i++) {
		snprintf(rel, sizeof(rel), "albums/%s/index.html", sub->albums[i].slug);
		if (exists_under(root, rel))
			hit = rel;
	}
	if (hit) {
		fprintf(stderr, "arcsync: %s/%s already exists; --out-dir never overwrites"
		    " (pick an empty or new folder)\n", root, hit);
		return 4;
	}
	return 0;
}

/* Copy pre-made thumbs for every asset of c from pool into dst. */
static int
copy_thumbs(const arcsync_catalog_t *c, const char *pool, const char *dst)
{
	char from[4096], to[4096];
	size_t i;
	if (arcsync_path_join(to, sizeof(to), dst, "thumbs") != 0 || arcsync_mkdir_p(to) != 0)
		return 4;
	for (i = 0; i < c->n_assets; i++) {
		const char *t = c->assets[i].thumb_rel;
		if (!t)
			continue;
		if (arcsync_path_join(from, sizeof(from), pool, t) != 0 ||
		    arcsync_path_join(to, sizeof(to), dst, t) != 0)
			return 4;
		if (arcsync_copy_file(from, to) != 0) {
			fprintf(stderr, "arcsync: cannot write %s\n", to);
			return 4;
		}
	}
	return 0;
}

static uint64_t
thumbs_bytes(const arcsync_catalog_t *c, const char *pool)
{
	char p[4096];
	struct stat sb;
	uint64_t t = 0;
	size_t i;
	for (i = 0; i < c->n_assets; i++)
		if (c->assets[i].thumb_rel &&
		    arcsync_path_join(p, sizeof(p), pool, c->assets[i].thumb_rel) == 0 &&
		    stat(p, &sb) == 0)
			t += (uint64_t)sb.st_size;
	return t;
}

static int
over_budget(const arcsync_opts_t *opts, uint64_t largest, uint64_t reserve, uint64_t budget)
{
	if (reserve >= budget)
		fprintf(stderr, "arcsync: index + thumbnails (%.1f MiB) exceed --media %s;"
		    " try a smaller --thumb-size\n", reserve / (1024.0 * 1024.0),
		    arcsync_media_name(opts->media));
	else
		fprintf(stderr, "arcsync: a single file (%.1f MiB) exceeds --media %s budget\n",
		    largest / (1024.0 * 1024.0), arcsync_media_name(opts->media));
	return 5;
}


int
arcsync_run_pipeline(arcsync_opts_t *opts)
{
	arcsync_catalog_t cat;
	arcsync_stage_t stage;
	const char *source;
	int is_dir;
	arcsync_stage_t pool;
	uint64_t budget, reserve, largest = 0;
	int nvols = 0, vi, rc = 0;
	vol_plan_t *plans = NULL;
	size_t *set_order = NULL;
	time_t t0 = time(NULL);

	arcsync_catalog_init(&cat);
	memset(&stage, 0, sizeof(stage));
	memset(&pool, 0, sizeof(pool));

	{
		static char deflib[512];
		if (opts->dir) {
			source = opts->dir;
			is_dir = 1;
		} else if (opts->library) {
			source = opts->library;
			is_dir = 0;
		} else {
			const char *home = getenv("HOME");
			snprintf(deflib, sizeof(deflib),
			    "%s/Pictures/Photos Library.photoslibrary", home ? home : "");
			if (access(deflib, R_OK) != 0) {
				#ifdef _WIN32
				fprintf(stderr, "arcsync: on Windows pass --dir PATH (Photos libraries are macOS-only)\n");
#else
				fprintf(stderr, "arcsync: no default Photos library; pass --library or --dir\n");
#endif
				return 2;
			}
			source = deflib;
			is_dir = 0;
		}
	}

	if (!opts->quiet)
		fprintf(stderr, "arcsync: library  %s\n", source);

	if (is_dir)
		rc = arcsync_scan_dir(source, opts, &cat);
	else
		rc = arcsync_scan_photos(source, opts, &cat);
	if (rc != 0)
		return rc;

	if (cat.n_assets == 0) {
		fprintf(stderr, "arcsync: no assets matched filters\n");
		arcsync_catalog_free(&cat);
		return 3;
	}

	arcsync_assign_dests(&cat);

	if (!opts->quiet)
		fprintf(stderr, "arcsync: assets   %zu photos, %zu videos (%zu skipped unknown)\n",
		    cat.n_photos, cat.n_videos, cat.n_skipped);

	budget = arcsync_media_budget(opts->media);
	{
		/* test hook: tiny disc size so make test can exercise --split */
		const char *e = getenv("ARCSYNC_MEDIA_BYTES");
		if (e && *e && budget != UINT64_MAX)
			budget = strtoull(e, NULL, 10);
	}

	/* first pass: estimate thumbs at ~1/4 byte per pixel */
	reserve = budget == UINT64_MAX ? 0 : index_reserve(&cat,
	    (uint64_t)cat.n_assets * (uint64_t)opts->thumb_size * (uint64_t)opts->thumb_size / 4);
	if (reserve >= budget ||
	    plan_volumes(&cat, budget - reserve, &plans, &nvols, &largest) != 0) {
		rc = over_budget(opts, largest, reserve, budget);
		arcsync_catalog_free(&cat);
		return rc;
	}
	if (nvols > 1 && !opts->split) {
		fprintf(stderr, "arcsync: staged %.1f GiB needs %d volumes (--media %s); pass --split\n",
		    cat.total_bytes / (1024.0 * 1024.0 * 1024.0), nvols,
		    arcsync_media_name(opts->media));
		rc = 5;
		goto fail;
	}

	if (opts->dry_run) {
		if (!opts->quiet) {
			fprintf(stderr, "arcsync: dry-run would write %d %s, %.1f MiB payload\n",
			    nvols, opts->out_dir ? "folder(s)" : "ISO(s)",
			    cat.total_bytes / (1024.0 * 1024.0));
		}
		if (opts->json) {
			printf("{\"version\":\"%s\",\"dry_run\":true,\"photos\":%zu,\"videos\":%zu,"
			    "\"bytes\":%llu,\"volumes\":%d,\"out\":\"%s\"}\n",
			    ARCSYNC_VERSION, cat.n_photos, cat.n_videos,
			    (unsigned long long)cat.total_bytes, nvols,
			    opts->out_dir ? opts->out_dir : opts->out);
		}
		free_plans(plans, nvols);
		arcsync_catalog_free(&cat);
		return 0;
	}

	/* thumbnails once for the whole set; every disc gets a copy */
	{
		const char *tmp = getenv("TMPDIR");
		pool.work_root = arcsync_aprintf("%s/arcsync-%d-thumbs",
		    tmp && *tmp ? tmp : "/tmp", (int)getpid());
	}
	pool.stage_root = arcsync_xstrdup(pool.work_root);
	arcsync_rm_rf(pool.work_root);
	if (arcsync_mkdir_p(pool.stage_root) != 0) {
		rc = 4;
		goto fail;
	}
	rc = arcsync_make_thumbs(&cat, &pool, opts);
	if (rc != 0)
		goto fail;

	/* second pass with real thumb sizes */
	if (budget != UINT64_MAX) {
		free_plans(plans, nvols);
		plans = NULL;
		reserve = index_reserve(&cat, thumbs_bytes(&cat, pool.stage_root));
		if (reserve >= budget ||
		    plan_volumes(&cat, budget - reserve, &plans, &nvols, &largest) != 0) {
			rc = over_budget(opts, largest, reserve, budget);
			plans = NULL;
			goto fail;
		}
		if (nvols > 1 && !opts->split) {
			fprintf(stderr, "arcsync: needs %d volumes with index (--media %s); pass --split\n",
			    nvols, arcsync_media_name(opts->media));
			rc = 5;
			goto fail;
		}
	}
	set_order = arcsync_xmalloc((cat.n_assets ? cat.n_assets : 1) * sizeof(size_t));
	{
		size_t k, m = 0;
		for (vi = 0; vi < nvols; vi++)
			for (k = 0; k < plans[vi].n; k++) {
				set_order[m++] = plans[vi].idx[k];
				cat.assets[plans[vi].idx[k]].disc = vi + 1;
			}
	}

	/* --out-dir: check every destination before writing anything */
	if (opts->out_dir) {
		for (vi = 0; vi < nvols && rc == 0; vi++) {
			arcsync_catalog_t sub;
			char *root = volume_root(opts, vi + 1, nvols);
			catalog_from_plan(&cat, &plans[vi], &sub);
			rc = outdir_preflight(root, &sub, nvols > 1 ? &cat : &sub, nvols);
			catalog_from_plan_free_shallow(&sub);
			free(root);
		}
		if (rc != 0)
			goto fail;
	}

	if (!opts->quiet)
		fprintf(stderr, "arcsync: staged   %.1f MiB → %d volume(s) (--media %s%s)\n",
		    cat.total_bytes / (1024.0 * 1024.0), nvols, arcsync_media_name(opts->media),
		    opts->split ? " --split" : "");

	for (vi = 0; vi < nvols; vi++) {
		arcsync_catalog_t sub;
		char *outp;
		catalog_from_plan(&cat, &plans[vi], &sub);
		if (opts->out_dir) {
			outp = volume_root(opts, vi + 1, nvols);
			stage.work_root = NULL;
			stage.stage_root = arcsync_xstrdup(outp);
			if (arcsync_mkdir_p(outp) != 0) {
				fprintf(stderr, "arcsync: cannot create %s\n", outp);
				rc = 4;
				goto volfail;
			}
		} else {
			outp = out_path_for_volume(opts, vi + 1, nvols);
			rc = arcsync_stage_begin(&stage);
			if (rc != 0) {
				free(outp);
				catalog_from_plan_free_shallow(&sub);
				goto fail;
			}
		}
		rc = arcsync_copy_assets(&sub, &stage, opts);
		if (rc != 0)
			goto volfail;
		rc = copy_thumbs(nvols > 1 ? &cat : &sub, pool.stage_root, stage.stage_root);
		if (rc != 0)
			goto volfail;
		rc = arcsync_write_html(&sub, &stage, opts, vi + 1, nvols, plans[vi].bytes);
		if (rc != 0)
			goto volfail;
		if (nvols > 1) {
			rc = arcsync_write_set_index(&cat, set_order, &stage, opts, vi + 1, nvols);
			if (rc != 0)
				goto volfail;
		}
		rc = arcsync_write_sidecar(&sub, &stage, opts);
		if (rc != 0)
			goto volfail;
		if (opts->out_dir) {
			if (!opts->quiet)
				fprintf(stderr, "arcsync: folder   %s\n", outp);
			if (opts->verify) {
				rc = arcsync_verify_tree(&sub, outp, opts);
				if (rc != 0)
					goto volfail;
			}
		} else {
			rc = arcsync_make_iso(&stage, opts, outp);
			if (rc != 0)
				goto volfail;
			if (opts->verify) {
				rc = arcsync_verify_iso(&sub, outp, opts);
				if (rc != 0)
					goto volfail;
			}
			if (opts->burn) {
				rc = arcsync_burn_iso(outp, opts);
				if (rc != 0)
					goto volfail;
			}
		}
		arcsync_stage_end(&stage, 0);
		catalog_from_plan_free_shallow(&sub);
		free(outp);
		continue;
volfail:
		/* never delete a partial --out-dir tree; say where it is */
		if (opts->out_dir) {
			fprintf(stderr, "arcsync: partial output left in %s\n", outp);
			arcsync_stage_end(&stage, 0);
		} else
			arcsync_stage_end(&stage, 1);
		catalog_from_plan_free_shallow(&sub);
		free(outp);
		goto fail;
	}

	if (!opts->quiet)
		fprintf(stderr, "arcsync: done     %d volume(s), %lds\n", nvols,
		    (long)(time(NULL) - t0));
	if (opts->json) {
		printf("{\"version\":\"%s\",\"photos\":%zu,\"videos\":%zu,\"bytes\":%llu,"
		    "\"volumes\":%d,\"out\":\"%s\",\"burn\":%s,\"verified\":%s}\n",
		    ARCSYNC_VERSION, cat.n_photos, cat.n_videos,
		    (unsigned long long)cat.total_bytes, nvols,
		    opts->out_dir ? opts->out_dir : opts->out,
		    opts->burn ? "true" : "false", opts->verify ? "true" : "false");
	}
	rc = 0;

fail:
	free(set_order);
	free_plans(plans, nvols);
	if (pool.work_root)
		arcsync_rm_rf(pool.work_root);
	free(pool.work_root);
	free(pool.stage_root);
	arcsync_catalog_free(&cat);
	return rc;
}
