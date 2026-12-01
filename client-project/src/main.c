/*
 * main.c
 *
 * UDP Client - Unit Converter
 *
 * Computer Networks assignment
 */

#if defined WIN32
#include <winsock.h>
typedef int socklen_t;
#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netdb.h>
#define closesocket close
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "protocol.h"

#define NO_ERROR 0
#define RECV_BUF_SIZE 256

void clearwinsock() {
#if defined WIN32
	WSACleanup();
#endif
}

static void print_usage(void) {
	printf("Uso: client-project [-s server] [-p port] -r \"FROM TO valore\"\n");
}

static int parse_port(const char *str) {
	char *endptr;
	long port = strtol(str, &endptr, 10);
	if (*str == '\0' || *endptr != '\0' || port <= 0 || port > 65535) {
		return -1;
	}
	return (int)port;
}

static int is_valid_number(const char *s, float *out_val) {
	if (s == NULL || *s == '\0') {
		return 0;
	}
	int i = 0;
	if (s[i] == '+' || s[i] == '-') {
		i++;
	}
	int has_digits = 0;
	int has_dot = 0;
	for (; s[i] != '\0'; i++) {
		if (s[i] >= '0' && s[i] <= '9') {
			has_digits = 1;
		} else if (s[i] == '.') {
			if (has_dot) {
				return 0;
			}
			has_dot = 1;
		} else {
			return 0;
		}
	}
	if (!has_digits) {
		return 0;
	}

	char *endptr = NULL;
	*out_val = strtof(s, &endptr);
	if (endptr == NULL || *endptr != '\0') {
		return 0;
	}
	return 1;
}

static int parse_args(int argc, char *argv[], const char **server_name, int *port, const char **r_arg) {
	*server_name = DEFAULT_SERVER_NAME;
	*port = SERVER_PORT;
	*r_arg = NULL;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-s") == 0) {
			if (i + 1 >= argc) {
				return -1;
			}
			*server_name = argv[++i];
		} else if (strcmp(argv[i], "-p") == 0) {
			if (i + 1 >= argc) {
				return -1;
			}
			*port = parse_port(argv[++i]);
			if (*port < 0) {
				return -1;
			}
		} else if (strcmp(argv[i], "-r") == 0) {
			if (i + 1 >= argc) {
				return -1;
			}
			*r_arg = argv[++i];
		} else {
			return -1;
		}
	}

	return (*r_arg == NULL) ? -1 : 0;
}

static int parse_request_str(const char *r_arg, char *from_out, char *to_out, float *val_out) {
	char from_token[64];
	char to_token[64];
	char val_token[64];
	char extra_token[64];

	int count = sscanf(r_arg, "%63s %63s %63s %63s", from_token, to_token, val_token, extra_token);
	if (count != 3) {
		return -1;
	}

	if (strlen(from_token) == 0 || strlen(from_token) >= UNIT_LEN ||
	    strlen(to_token) == 0 || strlen(to_token) >= UNIT_LEN) {
		return -1;
	}

	if (!is_valid_number(val_token, val_out)) {
		return -1;
	}

	memcpy(from_out, from_token, strlen(from_token) + 1);
	memcpy(to_out, to_token, strlen(to_token) + 1);
	return 0;
}

int main(int argc, char *argv[]) {
	const char *server_name = NULL;
	const char *r_arg = NULL;
	int port = SERVER_PORT;

	if (parse_args(argc, argv, &server_name, &port, &r_arg) < 0) {
		print_usage();
		return EXIT_FAILURE;
	}

	char from_token[UNIT_LEN];
	char to_token[UNIT_LEN];
	float input_val = 0.0f;
	if (parse_request_str(r_arg, from_token, to_token, &input_val) < 0) {
		print_usage();
		return EXIT_FAILURE;
	}

#if defined WIN32
	// Initialize Winsock
	WSADATA wsa_data;
	int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);
	if (result != NO_ERROR) {
		fprintf(stderr, "Error at WSAStartup()\n");
		return EXIT_FAILURE;
	}
#endif

	int my_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (my_socket < 0) {
		fprintf(stderr, "Errore nella creazione della socket\n");
		clearwinsock();
		return EXIT_FAILURE;
	}

#if defined WIN32
	DWORD timeout = TIMEOUT_SEC * 1000;
#else
	struct timeval timeout = { TIMEOUT_SEC, 0 };
#endif
	setsockopt(my_socket, SOL_SOCKET, SO_RCVTIMEO, (const char *) &timeout, sizeof(timeout));

	struct hostent *host = gethostbyname(server_name);
	if (host == NULL || host->h_addr_list[0] == NULL) {
		fprintf(stderr, "Errore nella risoluzione dell'host: %s\n", server_name);
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	struct sockaddr_in server_addr;
	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_port = htons((unsigned short)port);
	memcpy(&server_addr.sin_addr, host->h_addr_list[0], sizeof(server_addr.sin_addr));

	conversion_request_t req;
	memset(&req, 0, sizeof(req));
	memcpy(req.from, from_token, strlen(from_token));
	memcpy(req.to, to_token, strlen(to_token));

	uint32_t net_val;
	memcpy(&net_val, &input_val, sizeof(float));
	req.value = htonl(net_val);

	int sent = sendto(my_socket, (const char *)&req, sizeof(req), 0,
	                  (struct sockaddr *)&server_addr, sizeof(server_addr));
	if (sent != (int)sizeof(req)) {
		fprintf(stderr, "Errore nell'invio della richiesta\n");
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	char recv_buf[RECV_BUF_SIZE];
	struct sockaddr_in from_addr;
	socklen_t from_len = sizeof(from_addr);
	memset(&from_addr, 0, sizeof(from_addr));

	int recv_len = recvfrom(my_socket, recv_buf, sizeof(recv_buf), 0,
	                        (struct sockaddr *)&from_addr, &from_len);
	if (recv_len < 0) {
		fprintf(stderr, "Errore o timeout nella ricezione della risposta\n");
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	if (from_addr.sin_addr.s_addr != server_addr.sin_addr.s_addr ||
	    from_addr.sin_port != server_addr.sin_port) {
		fprintf(stderr, "Risposta ricevuta da un mittente non atteso\n");
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	if (recv_len != (int)sizeof(conversion_response_t)) {
		fprintf(stderr, "Risposta di dimensione non valida (%d byte)\n", recv_len);
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	conversion_response_t resp;
	memcpy(&resp, recv_buf, sizeof(resp));

	closesocket(my_socket);
	clearwinsock();

	uint32_t status = ntohl(resp.status);
	uint32_t resp_net_val = ntohl(resp.value);
	float resp_val = 0.0f;
	memcpy(&resp_val, &resp_net_val, sizeof(float));

	const char *resolved_ip = inet_ntoa(server_addr.sin_addr);

	switch (status) {
	case STATUS_OK:
		printf("Ricevuto risultato dal server %s (ip %s). %.2f %s = %.2f %s\n",
		       server_name, resolved_ip, input_val, from_token, resp_val, to_token);
		return EXIT_SUCCESS;
	case STATUS_INVALID_UNIT:
		printf("Ricevuto risultato dal server %s (ip %s). Simbolo non supportato\n",
		       server_name, resolved_ip);
		return EXIT_SUCCESS;
	case STATUS_INCOMPATIBLE_UNITS:
		printf("Ricevuto risultato dal server %s (ip %s). Grandezze incompatibili\n",
		       server_name, resolved_ip);
		return EXIT_SUCCESS;
	case STATUS_INVALID_VALUE:
		printf("Ricevuto risultato dal server %s (ip %s). Valore non valido\n",
		       server_name, resolved_ip);
		return EXIT_SUCCESS;
	default:
		fprintf(stderr, "Risposta non valida dal server %s (ip %s): codice %u\n",
		        server_name, resolved_ip, (unsigned int)status);
		return EXIT_FAILURE;
	}
} // main end
