unit Internet;
interface
uses Network;

function  InetParseURL(const URL: ShortString; var Scheme, Host: ShortString;
                       var Port: LongInt; var Path: ShortString): LongInt; external name 'bp7_inet_parse_url';
procedure InetBuildHTTPGet(const Host, Path: ShortString; var OutReq: ShortString); external name 'bp7_inet_build_http_get';
function  InetDNSResolve(const Host: ShortString): Cardinal; external name 'bp7_inet_dns_resolve';

implementation
end.
