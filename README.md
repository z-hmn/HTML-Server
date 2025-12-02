# HTML-Server

A minimal single-file HTTP server written in C. Designed to be as small and understandable as possible while still serving real HTML files.

## Features

- Single-file C implementation
- Serves `index.html` automatically if present
- Falls back to a built-in HTML page
- Basic support for `.html`, `.css`, and `.js` content types
- Rejects simple path traversal attempts (`..`)
- No external dependencies

## Building

Run: gcc -O2 -Wall -o tiny-httpd tiny-httpd.c

## Running

Run: ./tiny-httpd 8080

Then open `http://localhost:8080/` in your browser.  
If `index.html` exists in the current directory, it will be served. Otherwise the server returns a small built-in page.

## Notes

- Single-threaded; processes one connection at a time
- Only supports basic `GET` requests
- Intended for learning and simple local testing, not production deployment



