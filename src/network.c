
#include "hfeasy.h"

static const char *config_page_wifi =
	"<h3>WiFi settings</h3>"\
	"<form action=\"config_wifi\" method=\"GET\"><table>"\
	"<TR><TD>Mode<TD><select name=\"wmode\">"\
	"<option %s value=0>AP</option>"\
	"<option %s value=1>Client</option>"\
	"<option %s value=2>AP+Client</option>"\
	"</select>"\
	"<TR><TD>Client SSID<TD><input type=\"text\" name=\"stassid\" value=\"%s\">"\
	"<TR><TD>Encryption<TD><select name=\"staauth\">"\
	"<option %s value=0>Open</option>"\
	"<option %s value=1>WPA</option>"\
	"<option %s value=2>WPA2</option>"\
	"</select>"\
	"<select name=\"staenc\">"\
	"<option %s value=0>NONE</option>"\
	"<option %s value=1>TKIP</option>"\
	"<option %s value=2>AES</option>"\
	"</select>"\
	"<TR><TD>Password<TD><input type=\"text\" name=\"stapass\" value=\"%s\">"\
	"</table><input type=\"submit\" value=\"Apply\" name=\"apply\"></form>";
	
static int USER_FUNC httpd_page_config_wifi(char *url, char *rsp, size_t size)
{
	char tmp[150], ans[150];
	char *words[5] = {NULL};
	int ret;
	int wmode = 0, auth = 0, enc = 0;
	char ssid[50] = "", pass[50] = "";
	
	
	ret = httpd_arg_find(url, "apply", tmp);
	if (ret > 0) {
		
		ret = httpd_arg_find(url, "wmode", tmp);
		if (ret > 0) {
			wmode = atoi(tmp);
		}
		ret = httpd_arg_find(url, "staauth", tmp);
		if (ret > 0) {
			auth = atoi(tmp);
		}
		ret = httpd_arg_find(url, "staenc", tmp);
		if (ret > 0) {
			enc = atoi(tmp);
		}
		
		ret = httpd_arg_find(url, "stassid", tmp);
		if (ret > 0)
			strcpy(ssid, tmp);

		ret = httpd_arg_find(url, "stapass", tmp);
		if (ret > 0)
			strcpy(pass, tmp);
		

		sprintf(tmp, "AT+WMODE=%s\r\n", wmode==0?"AP":(wmode==1?"STA":"APSTA"));
		hfat_send_cmd(tmp, sizeof(tmp), ans, 150);

		sprintf(tmp, "AT+WSSSID=%s\r\n", ssid);
		hfat_send_cmd(tmp, sizeof(tmp), ans, 150);

		sprintf(tmp, "AT+WSKEY=%s,%s,%s\r\n", auth==0?"OPEN":(auth==1?"WPAPSK":(auth==2?"WPA2PSK":"")), enc==0?"NONE":(enc==1?"TKIP":(enc==2?"AES":"")), pass);
		hfat_send_cmd(tmp, sizeof(tmp), ans, 150);
		
	} else {
		hfat_send_cmd("AT+WMODE\r\n", sizeof("AT+WMODE\r\n"), ans, 150);
		if (hfat_get_words(ans, words, 2) >= 2) {
			if ((ans[0]=='+') && (ans[1]=='o') && (ans[2]=='k')) {
				if (strcmp(words[1], "AP") == 0)
					wmode = 0;
				else if (strcmp(words[1], "STA") == 0)
					wmode = 1;
				else if (strcmp(words[1], "APSTA") == 0)
					wmode = 2;
			} else
				log_printf("network: failed to read WiFi mode");
		} else
			log_printf("network: failed to read WiFi mode");

		hfat_send_cmd("AT+WSSSID\r\n", sizeof("AT+WSSSID\r\n"), ans, 150);
		if (hfat_get_words(ans, words, 2) >= 2) {
			if ((ans[0]=='+') && (ans[1]=='o') && (ans[2]=='k')) {
				strcpy(ssid, words[1]);
			} else {
				log_printf("network: failed to read client SSID");
			}
		} else {
			log_printf("network: failed to read client SSID");
		}
		hfat_send_cmd("AT+WSKEY\r\n", sizeof("AT+WSKEY\r\n"), ans, 150);
		ret = hfat_get_words(ans, words, 4);
		if (ret >= 3) {
			if ((ans[0]=='+') && (ans[1]=='o') && (ans[2]=='k')) {
				if (strcmp(words[1], "OPEN") == 0)
					auth = 0;
				else if (strcmp(words[1], "WPAPSK") == 0)
					auth = 1;
				else if (strcmp(words[1], "WPA2PSK") == 0)
					auth = 2;
				
				if (strcmp(words[2], "NONE") == 0)
					enc = 0;
				else if (strcmp(words[2], "TKIP") == 0)
					enc = 1;
				else if (strcmp(words[2], "AES") == 0)
					enc = 2;

				if (ret >= 4)
					strcpy(pass, words[3]);
			} else {
				log_printf("network: failed to read WiFi security");
			}
		} else {
			log_printf("network: failed to read WiFi security");
		}
	}
	
	return snprintf(rsp, size, config_page_wifi,
					wmode == 0 ? "selected" : "",
					wmode == 1 ? "selected" : "",
					wmode == 2 ? "selected" : "",
					ssid,
					auth == 0 ? "selected" : "",
					auth == 1 ? "selected" : "",
					auth == 2 ? "selected" : "",
					enc == 0 ? "selected" : "",
					enc == 1 ? "selected" : "",
					enc == 2 ? "selected" : "",
					pass);
}

static const char *config_page_network =
	"<h3>Network settings</h3>"\
	"<form action=\"config_network\" method=\"GET\"><table>"\
	"<TR><TD>DHCP (automatic IP)<TD><input id=\"idhcp\" %s type=\"checkbox\" name=\"dhcp\" value=\"1\" onclick=\"check()\">"\
	"<TR><TD>IP address<TD><input id=\"iip\" type=\"text\" name=\"ip\" value=\"%s\">"\
	"<TR><TD>Subnet mask<TD><input id=\"imask\" type=\"text\" name=\"mask\" value=\"%s\">"\
	"<TR><TD>Gateway<TD><input id=\"igw\" type=\"text\" name=\"gw\" value=\"%s\">"\
	"<TR><TD>DNS<TD><input id=\"idns\" type=\"text\" name=\"dns\" value=\"%s\">"\
	"</table><input type=\"submit\" value=\"Apply\" name=\"apply\"></form>"\
	"<script type=\"text/javascript\">"\
	"function check() {"\
  "if(document.getElementById(\"idhcp\").checked == true){"\
	"document.getElementById(\"iip\").disabled = true;"\
	"document.getElementById(\"imask\").disabled = true;"\
	"document.getElementById(\"igw\").disabled = true;"\
	"document.getElementById(\"idns\").disabled = true;"\
	"}else{"\
	"document.getElementById(\"iip\").disabled = false;"\
	"document.getElementById(\"imask\").disabled = false;"\
	"document.getElementById(\"igw\").disabled = false;"\
	"document.getElementById(\"idns\").disabled = false;"\
	"}}"\
	"check();"\
	"</script>";

static int USER_FUNC httpd_page_config_network(char *url, char *rsp, size_t size)
{
	char tmp[150], ans[150];
	char *words[6] = {NULL};
	char dhcp = 0, ip[20], mask[20], gw[20], dns[20];
	int ret;
	
	strcpy(ip, "");
	strcpy(mask, "");
	strcpy(gw, "");
	strcpy(dns, "");

	ret = httpd_arg_find(url, "apply", tmp);
	if (ret > 0) {
		ret = httpd_arg_find(url, "dhcp", tmp);
		if (ret > 0) {
			dhcp = 1;
			hfat_send_cmd("AT+WANN=DHCP\r\n", sizeof("AT+WANN=DHCP\r\n"), ans, 64);
		} else {
			ret = httpd_arg_find(url, "ip", tmp);
			if (ret > 0)
				strcpy(ip, tmp);
			
			ret = httpd_arg_find(url, "mask", tmp);
			if (ret > 0)
				strcpy(mask, tmp);

			ret = httpd_arg_find(url, "gw", tmp);
			if (ret > 0)
				strcpy(gw, tmp);

			sprintf(tmp, "AT+WANN=static,%s,%s,%s\r\n", ip, mask, gw);
			hfat_send_cmd(tmp, sizeof(tmp), ans, 150);

			/* set dns */
			ret = httpd_arg_find(url, "dns", tmp);
			if (ret > 0)
				strcpy(dns, tmp);
			sprintf(tmp, "AT+WSDNS=%s\r\n", dns);
			hfat_send_cmd(tmp, sizeof(tmp), ans, 150);
		}
	} else {
		/* get params */
		hfat_send_cmd("AT+WANN\r\n", sizeof("AT+WANN\r\n"), ans, 150);
		if (hfat_get_words(ans, words, 5) >= 5) {
			if ((ans[0]=='+') && (ans[1]=='o') && (ans[2]=='k')) {
				if (strcmp(words[1], "DHCP") == 0)
					dhcp = 1;
				
				strcpy(ip, words[2]);
				strcpy(mask, words[3]);
				strcpy(gw, words[4]);
			} else
				log_printf("network: failed to read IP settings");
		} else
			log_printf("network: failed to read IP settings");
		hfat_send_cmd("AT+WSDNS\r\n", sizeof("AT+WSDNS\r\n"), ans, 150);
		if (hfat_get_words(ans, words, 2) >= 2) {
			if ((ans[0]=='+') && (ans[1]=='o') && (ans[2]=='k'))
				strcpy(dns, words[1]);
			else
				log_printf("network: failed to read DNS");
		} else
			log_printf("network: failed to read DNS");
	} 
	
	return snprintf(rsp, size, config_page_network,
					dhcp ? "checked": "", ip, mask, gw, dns);
}

static void USER_FUNC httpd_page_config(char *url, char *rsp)
{
	size_t used = 0;
	int n, wifi_request = strncmp(url, "/config_wifi", sizeof("/config_wifi") - 1) == 0;
	int device_request = strncmp(url, "/config?", sizeof("/config?") - 1) == 0;

	n = snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "%s<h2>Network</h2>", hfeasy_web_header);
	if (n < 0 || n >= HTTPD_MAX_PAGE_SIZE)
		goto page_error;
	used = n;

	n = httpd_page_config_network(wifi_request || device_request ? "/config_network" : url,
	                              rsp + used, HTTPD_MAX_PAGE_SIZE - used);
	if (n < 0 || (size_t)n >= HTTPD_MAX_PAGE_SIZE - used)
		goto page_error;
	used += n;

	n = httpd_page_config_wifi(wifi_request ? url : "/config_wifi",
	                           rsp + used, HTTPD_MAX_PAGE_SIZE - used);
	if (n < 0 || (size_t)n >= HTTPD_MAX_PAGE_SIZE - used)
		goto page_error;
	used += n;

	n = config_device_section(device_request ? url : "/config",
	                          rsp + used, HTTPD_MAX_PAGE_SIZE - used);
	if (n < 0 || (size_t)n >= HTTPD_MAX_PAGE_SIZE - used)
		goto page_error;
	used += n;

	n = snprintf(rsp + used, HTTPD_MAX_PAGE_SIZE - used, "%s", hfeasy_web_footer);
	if (n < 0 || (size_t)n >= HTTPD_MAX_PAGE_SIZE - used)
		goto page_error;
	log_printf("page_size=%d\r\n", (int)(used + n));
	return;

page_error:
	log_printf("network: page exceeds response buffer");
	snprintf(rsp, HTTPD_MAX_PAGE_SIZE, "%s<p>Unable to display network settings.</p>%s",
	         hfeasy_web_header, hfeasy_web_footer);
}


void USER_FUNC network_init(void)
{
	/* wait for wifi driver init */
	while (!hfnet_wifi_is_active())
		msleep(100);

	httpd_add_page("/config_network", httpd_page_config, NULL);
	httpd_add_page("/config_wifi", httpd_page_config, NULL);
	httpd_add_page("/config", httpd_page_config, NULL);
}
