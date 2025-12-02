// tiny-httpd.c
// Minimal single-file HTTP server (synchronous, single-threaded).
// Compile: gcc -O2 -Wall -o tiny-httpd tiny-httpd.c
// Run: ./tiny-httpd 8080

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <sys/stat.h>

int listenfd = -1;

void handle_sigint(int _) {
    if (listenfd >= 0) close(listenfd);
    fprintf(stderr, "\nshutting down.\n");
    exit(0);
}

/* send all bytes */
ssize_t send_all(int fd, const void *buf, size_t len) {
    const char *p = buf;
    size_t remaining = len;
    while (remaining) {
        ssize_t s = send(fd, p, remaining, 0);
        if (s <= 0) return s;
        p += s;
        remaining -= s;
    }
    return len;
}

/* attempt to read file into buffer, return malloc'd buffer and size via out_size.
   returns NULL if file not found or error. Caller free()s buffer. */
char *read_file(const char *path, size_t *out_size) {
    struct stat st;
    if (stat(path, &st) < 0) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = malloc(st.st_size);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, st.st_size, f) != (size_t)st.st_size) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    *out_size = st.st_size;
    return buf;
}

int main(int argc, char **argv) {
    const char *port = (argc > 1) ? argv[1] : "8080";

    signal(SIGINT, handle_sigint);

    struct addrinfo hints, *res, *rp;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;     // IPv4 or IPv6
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;     // for bind

    if (getaddrinfo(NULL, port, &hints, &res) != 0) {
        perror("getaddrinfo");
        return 1;
    }

    for (rp = res; rp; rp = rp->ai_next) {
        listenfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (listenfd < 0) continue;
        int yes = 1;
        setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        if (bind(listenfd, rp->ai_addr, rp->ai_addrlen) == 0) break;
        close(listenfd);
        listenfd = -1;
    }
    freeaddrinfo(res);
    if (listenfd < 0) {
        fprintf(stderr, "bind failed\n");
        return 1;
    }

    if (listen(listenfd, 10) < 0) {
        perror("listen");
        close(listenfd);
        return 1;
    }

    printf("tiny-httpd listening on port %s\n", port);

    // Default built-in HTML if index.html not found
    const char *builtin_html =
        "<!doctype html>\n"
        "<html><head><meta charset=\"utf-8\"><title>tiny-httpd</title></head>\n"
        "<body><h1>It works!</h1><p>This is a tiny C HTTP server.</p></body></html>\n";

    while (1) {
        struct sockaddr_storage client_addr;
        socklen_t addrlen = sizeof(client_addr);
        int client = accept(listenfd, (struct sockaddr*)&client_addr, &addrlen);
        if (client < 0) {
            perror("accept");
            continue;
        }

        // read request (very simply: read first 8KB, enough for simple GETs)
        char req[8192];
        ssize_t r = recv(client, req, sizeof(req)-1, 0);
        if (r <= 0) { close(client); continue; }
        req[r] = '\0';

        // parse first line: METHOD PATH HTTP/...
        char method[16], path[256];
        if (sscanf(req, "%15s %255s", method, path) != 2) {
            close(client); continue;
        }

        // only support GET
        if (strcmp(method, "GET") != 0) {
            const char *resp = "HTTP/1.1 405 Method Not Allowed\r\nConnection: close\r\n\r\n";
            send_all(client, resp, strlen(resp));
            close(client);
            continue;
        }

        // normalize path: "/" => "/index.html"
        const char *file_to_serve = NULL;
        size_t file_size = 0;
        char *file_buf = NULL;
        if (strcmp(path, "/") == 0) {
            // try index.html in cwd first
            file_buf = read_file("index.html", &file_size);
            if (file_buf) file_to_serve = "index.html";
        } else {
            // strip leading '/'
            const char *local = path + 1;
            // prevent path traversal in this tiny server: disallow '..'
            if (strstr(local, "..") != NULL) {
                const char *resp = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n";
                send_all(client, resp, strlen(resp));
                close(client);
                continue;
            }
            file_buf = read_file(local, &file_size);
            if (file_buf) file_to_serve = local;
        }

        if (!file_buf) {
            // serve built-in HTML
            char header[256];
            int body_len = strlen(builtin_html);
            int hlen = snprintf(header, sizeof(header),
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "Content-Length: %d\r\n"
                "Connection: close\r\n"
                "\r\n", body_len);
            send_all(client, header, hlen);
            send_all(client, builtin_html, body_len);
        } else {
            // naive content-type detection: serve text/html or octet-stream
            const char *ct = "application/octet-stream";
            const char *dot = strrchr(file_to_serve, '.');
            if (dot && strcmp(dot, ".html") == 0) ct = "text/html; charset=utf-8";
            else if (dot && strcmp(dot, ".css") == 0) ct = "text/css";
            else if (dot && strcmp(dot, ".js") == 0) ct = "application/javascript";
            // send headers + file
            char header[256];
            int hlen = snprintf(header, sizeof(header),
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: %s\r\n"
                "Content-Length: %zu\r\n"
                "Connection: close\r\n"
                "\r\n", ct, file_size);
            send_all(client, header, hlen);
            send_all(client, file_buf, file_size);
            free(file_buf);
        }

        close(client);
    }

    // unreachable
    close(listenfd);
    return 0;
}
