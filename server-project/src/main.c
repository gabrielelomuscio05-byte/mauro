/*
 * main.c
 *
 * UDP Server - Unit Converter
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

typedef enum { LENGTH, MASS } quantity_t;

typedef struct {
	const char *symbol;
	quantity_t quantity;
	double factor;    // 1 unit = factor metres (LENGTH) or kilograms (MASS)
} unit_t;

static const unit_t UNITS[] = {
	{"m",  LENGTH, 1.0},    {"km", LENGTH, 1000.0}, {"ft", LENGTH, 0.3048},
	{"yd", LENGTH, 0.9144}, {"mi", LENGTH, 1609.344},
	{"g",  MASS,   0.001},  {"kg", MASS,   1.0},    {"oz", MASS,   0.028349523},
	{"lb", MASS,   0.45359237},
};

/*
 * Converts a value from one unit to another of the same quantity.
 * Example: 26.2 mi -> km is convert(26.2f, 1609.344, 1000.0) = 42.16 km
 */
float convert(float value, double factor_from, double factor_to) {
	return (float)(value * factor_from / factor_to);  // double math: same result on every machine
}

static const unit_t *find_unit(const char *symbol) {
	size_t count = sizeof(UNITS) / sizeof(UNITS[0]);
	for (size_t i = 0; i < count; i++) {
		if (strcmp(UNITS[i].symbol, symbol) == 0) {
			return &UNITS[i];
		}
	}
	return NULL;
}

void clearwinsock() {
#if defined WIN32
	WSACleanup();
#endif
}

static int parse_port(const char *str) {
	char *endptr;
	long port = strtol(str, &endptr, 10);
	if (*str == '\0' || *endptr != '\0' || port <= 0 || port > 65535) {
		return -1;
	}
	return (int)port;
}

static void handle_request(const conversion_request_t *req, struct in_addr client_ip,
                           conversion_response_t *resp) {
	char from_str[UNIT_LEN + 1] = {0};
	char to_str[UNIT_LEN + 1] = {0};
	memcpy(from_str, req->from, UNIT_LEN);
	memcpy(to_str, req->to, UNIT_LEN);
	from_str[UNIT_LEN] = '\0';
	to_str[UNIT_LEN] = '\0';

	uint32_t host_val = ntohl(req->value);
	float val = 0.0f;
	memcpy(&val, &host_val, sizeof(float));

	printf("Richiesta '%s %s %.2f' dal client ip %s\n",
	       from_str, to_str, val, inet_ntoa(client_ip));
	fflush(stdout);

	memset(resp, 0, sizeof(*resp));

	const unit_t *u_from = find_unit(from_str);
	const unit_t *u_to = find_unit(to_str);

	if (u_from == NULL || u_to == NULL) {
		resp->status = htonl(STATUS_INVALID_UNIT);
		resp->value = 0;
	} else if (u_from->quantity != u_to->quantity) {
		resp->status = htonl(STATUS_INCOMPATIBLE_UNITS);
		resp->value = 0;
	} else if (!(val > 0.0f && val <= MAX_VALUE)) {
		resp->status = htonl(STATUS_INVALID_VALUE);
		resp->value = 0;
	} else {
		float converted = convert(val, u_from->factor, u_to->factor);
		resp->status = htonl(STATUS_OK);
		uint32_t net_res;
		memcpy(&net_res, &converted, sizeof(float));
		resp->value = htonl(net_res);
	}
}

int main(int argc, char *argv[]) {
	// Disable stdout buffering so that log lines are printed immediately
	setvbuf(stdout, NULL, _IONBF, 0);

	int port = SERVER_PORT;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-p") == 0) {
			if (i + 1 >= argc) {
				fprintf(stderr, "Uso: server-project [-p port]\n");
				return EXIT_FAILURE;
			}
			port = parse_port(argv[++i]);
			if (port < 0) {
				fprintf(stderr, "Uso: server-project [-p port]\n");
				return EXIT_FAILURE;
			}
		} else {
			fprintf(stderr, "Uso: server-project [-p port]\n");
			return EXIT_FAILURE;
		}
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
		perror("Errore nella creazione della socket");
		clearwinsock();
		return EXIT_FAILURE;
	}

	struct sockaddr_in server_addr;
	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_port = htons((unsigned short)port);
	server_addr.sin_addr.s_addr = htonl(INADDR_ANY);

	if (bind(my_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
		perror("Errore nel bind della socket");
		closesocket(my_socket);
		clearwinsock();
		return EXIT_FAILURE;
	}

	while (1) {
		char recv_buf[RECV_BUF_SIZE];
		struct sockaddr_in client_addr;
		socklen_t client_len = sizeof(client_addr);
		memset(&client_addr, 0, sizeof(client_addr));

		int recv_len = recvfrom(my_socket, recv_buf, sizeof(recv_buf), 0,
		                        (struct sockaddr *)&client_addr, &client_len);
		if (recv_len != (int)sizeof(conversion_request_t)) {
			continue;
		}

		conversion_request_t req;
		memcpy(&req, recv_buf, sizeof(req));

		conversion_response_t resp;
		handle_request(&req, client_addr.sin_addr, &resp);

		sendto(my_socket, (const char *)&resp, sizeof(resp), 0,
		       (struct sockaddr *)&client_addr, client_len);
	}

	closesocket(my_socket);
	clearwinsock();
	return EXIT_SUCCESS;
} // main end
