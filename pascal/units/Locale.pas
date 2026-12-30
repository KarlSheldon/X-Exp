unit Locale;
interface
uses Exec;

const
  LOCALE_NAME = 'locale.library';

function OpenLocaleLib: Pointer; external name 'bp7_locale_open_lib';

implementation
end.
