#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>

struct lsinfo
{
    struct dirent ent;
    struct stat st;
};

int opt_n = 0; // no color
int opt_l = 0; // list
int opt_a = 0; // hidden entries, excluding . and ..
int opt_A = 0; // hidden entries only
int opt_w = 80;

int maxpathlen(struct lsinfo **infoarray, int begin, int end)
{
    int max = 0;
    int len;
    int i;

    for (i = begin; i < end; i++)
        max = (len = strlen(infoarray[i]->ent.d_name)) > max ? len : max;
    return max;
}

void print_infoarray(struct lsinfo **infoarray, int numinfo)
{
    int width[10];
    int nrows = 0;
    int ncols = 0;
    int tmp[10];
    int tmprows;
    int sum;
    int i, j, k;

    for (i = 0; i < 10; i++) {
        tmprows = numinfo/(i+1) + !!(numinfo%(i+1));
        for (sum = 0, j = 0; j < i+1; j++) {
            tmp[j] = maxpathlen(infoarray,
                    j*tmprows < numinfo ? j*tmprows : numinfo,
                    (j+1)*tmprows < numinfo ? (j+1)*tmprows : numinfo);
            sum += tmp[j] + (j ? 2 : 0);
        }

        if (sum > opt_w)
            break;

        memcpy(width, tmp, 10 * sizeof(int));
        nrows = tmprows;
        ncols = j;
    }


    for (i = 0; i < nrows; i++) {
        for (j = 0; j < ncols; j++) {
            k = i + j*nrows;
            if (k >= numinfo)
                continue;
            if (j)
                printf("  ");

            /* 01;36 symlink
             * 01;35 socket
             * 01;34 folder
             * 01;33 device
             * 33 fifo
             * 01;32 executable
             * 30;42 rwt
             */
            
            if (S_ISLNK(infoarray[k]->st.st_mode))
                printf("\x1b[01;36m");
            if (S_ISSOCK(infoarray[k]->st.st_mode))
                printf("\x1b[01;35m");
            if (S_ISCHR(infoarray[k]->st.st_mode) || S_ISBLK(infoarray[k]->st.st_mode))
                printf("\x1b[01;33m");
            if (S_ISFIFO(infoarray[k]->st.st_mode))
                printf("\x1b[33m");
            if (S_ISDIR(infoarray[k]->st.st_mode)) {
                if (infoarray[k]->st.st_mode & 01000)
                    printf("\x1b[30;42m");
                else
                    printf("\x1b[01;34m");
            }
            if (S_ISREG(infoarray[k]->st.st_mode))
                if (infoarray[k]->st.st_mode & 0111)
                    printf("\x1b[01;32m");

            printf("%-*s", width[j], infoarray[k]->ent.d_name);
            printf("\x1b[0m");
        }
        printf("\n");
    }

    /*
    for (i = 0; i < numinfo; i++) {
        printf("%02o %04o %d %d %s\n",
                infoarray[i]->st.st_mode >> 12,
                infoarray[i]->st.st_mode & 07777,
                infoarray[i]->st.st_uid,
                infoarray[i]->st.st_gid,
                infoarray[i]->ent.d_name);
    }
    */
}

int strcmp_with_numbers(const void *void_a, const void *void_b) {
   const char *a = void_a;
   const char *b = void_b;

   if (!a || !b) { // if one doesn't exist, other wins by default
      return a ? 1 : b ? -1 : 0;
   }
   if (isdigit(*a) && isdigit(*b)) { // if both start with numbers
      char *remainderA;
      char *remainderB;
      long valA = strtol(a, &remainderA, 10);
      long valB = strtol(b, &remainderB, 10);
      if (valA != valB)
         return valA - valB;
      // if you wish 7 == 007, comment out the next two lines
      else if (remainderB - b != remainderA - a) // equal with diff lengths
         return (remainderB - b) - (remainderA - a); // set 007 before 7
      else // if numerical parts equal, recurse
         return strcmp_with_numbers(remainderA, remainderB);
   }
   if (isdigit(*a) || isdigit(*b)) { // if just one is a number
      return isdigit(*a) ? -1 : 1; // numbers always come first
   }
   while (*a && *b) { // non-numeric characters
      if (isdigit(*a) || isdigit(*b))
         return strcmp_with_numbers(a, b); // recurse
      /*
      if (tolower(*a) != tolower(*b))
         return tolower(*a) - tolower(*b);
         */
      if (*a != *b)
         return *a - *b;
      a++;
      b++;
   }
   return *a ? 1 : *b ? -1 : 0;
}

int cmp_lsinfo(const void *aa, const void *bb)
{
    struct lsinfo *a = *(struct lsinfo **)aa;
    struct lsinfo *b = *(struct lsinfo **)bb;
    return strcmp_with_numbers(a->ent.d_name, b->ent.d_name);
}

struct lsinfo* readinfo(DIR *dir)
{
    struct dirent *ent;
    struct lsinfo *info;

    if (!(ent = readdir(dir)))
        return NULL;

    if (!(info = malloc(sizeof(struct lsinfo)))) {
        fprintf(stderr, "malloc(): %s\n", strerror(ENOMEM));
        exit(-1);
    }

    memset(info, 0, sizeof(struct lsinfo));
    memcpy(&info->ent, ent, sizeof(struct dirent));
    if (fstatat(dirfd(dir), ent->d_name, &info->st, AT_SYMLINK_NOFOLLOW) < 0)
        fprintf(stderr, "stat(\"%s\"): %s\n", ent->d_name, strerror(errno));

    return info;
}

int ls(char *pathname)
{
    DIR *dir;
    struct lsinfo *current;
    struct lsinfo **infoarray;
    int capacity = 10;
    int numinfo = 0;
    int i;

    if (!(dir = opendir(pathname))) {
        fprintf(stderr, "opendir(\"%s\"): %s\n", pathname, strerror(errno));
        return -1;
    }

    if (!(infoarray = malloc(capacity * sizeof(struct lsinfo *)))) {
        fprintf(stderr, "malloc(): %s\n", strerror(ENOMEM));
        exit(-1);
    }

    while ((current = readinfo(dir))) {
        if (current->ent.d_name[0] == '.')
            continue;
        if (numinfo >= capacity && !(infoarray = reallocarray(infoarray, capacity*=2, sizeof(struct lsinfo *)))) {
            fprintf(stderr, "reallocarray(): %s\n", strerror(ENOMEM));
            exit(-1);
        }
        infoarray[numinfo++] = current;
    }

    qsort(infoarray, numinfo, sizeof(struct lsinfo *), cmp_lsinfo);
    print_infoarray(infoarray, numinfo);

    for (i = 0; i < numinfo; i++)
        free(infoarray[i]);
    free(infoarray);
    closedir(dir);

    return 0;
}

int main(int argc, char **argv)
{
    int i;

    if (argc < 2)
        ls(".");

    for (i = 1; i < argc; i++)
        ls(argv[i]);
}
