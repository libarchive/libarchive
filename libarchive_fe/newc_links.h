/*-
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef LAFE_NEWC_LINKS_H
#define LAFE_NEWC_LINKS_H

/* Newc can put the data on the last name. Keep only headers until
 * the data arrives, all names are present, or the archive ends. */
struct newc_name {
	struct archive_entry *entry;
	struct newc_name *next;
};

struct newc_group {
	struct newc_group *next;
	struct newc_name *first, **tail;
	unsigned int remaining;
};

static int
newc_defer(struct newc_group **groups, struct archive *a,
    struct archive_entry *entry, struct newc_group **ready)
{
	struct newc_group **slot, *group;
	struct newc_name *name;
	struct archive_entry *first;
	const char *target;
	int format = archive_format(a);

	*ready = NULL;
	if ((format != ARCHIVE_FORMAT_CPIO_SVR4_NOCRC &&
	    format != ARCHIVE_FORMAT_CPIO_SVR4_CRC) ||
	    archive_entry_filetype(entry) != AE_IFREG ||
	    archive_entry_nlink(entry) < 2)
		return (0);

	target = archive_entry_hardlink(entry);
	slot = groups;
	if (target == NULL) {
		if (archive_entry_size(entry) != 0)
			return (0);
		group = calloc(1, sizeof(*group));
		if (group == NULL)
			lafe_errc(1, ENOMEM, "Cannot save newc group");
		group->remaining = archive_entry_nlink(entry);
		group->tail = &group->first;
		group->next = *groups;
		*groups = group;
	} else {
		for (; *slot != NULL; slot = &(*slot)->next) {
			first = (*slot)->first->entry;
			if (archive_entry_dev(first) == archive_entry_dev(entry) &&
			    archive_entry_ino64(first) == archive_entry_ino64(entry) &&
			    strcmp(archive_entry_pathname(first), target) == 0)
				break;
		}
		group = *slot;
		if (group == NULL)
			return (0);
	}

	name = calloc(1, sizeof(*name));
	if (name == NULL || (name->entry = archive_entry_clone(entry)) == NULL)
		lafe_errc(1, ENOMEM, "Cannot save newc header");
	*group->tail = name;
	group->tail = &name->next;
	if (--group->remaining == 0 || archive_entry_size(entry) > 0) {
		*slot = group->next;
		group->next = NULL;
		*ready = group;
	}
	return (1);
}

static void
newc_free_group(struct newc_group *group)
{
	struct newc_name *name;

	while ((name = group->first) != NULL) {
		group->first = name->next;
		archive_entry_free(name->entry);
		free(name);
	}
	free(group);
}
#endif
