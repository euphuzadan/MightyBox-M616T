#!/bin/sh
set -eu
mkdir -p "$1"
cd "$1"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Freetvbox test" \
  -keyout authority.key -out authority.pem 2> /dev/null
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Another authority" \
  -keyout other.key -out other.pem 2> /dev/null
openssl req -newkey rsa:2048 -nodes -subj "/CN=public.test" -keyout server.key -out server.csr 2> /dev/null
printf 'subjectAltName=DNS:public.test\n' > names
openssl x509 -req -in server.csr -CA authority.pem -CAkey authority.key -CAcreateserial -days 2 \
  -extfile names -out server.pem 2> /dev/null
