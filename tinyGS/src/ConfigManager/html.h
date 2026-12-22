/*
  htmlOptions.h - Static html to print the options on the cofig form
  
  Copyright (C) 2020 -2021 @G4lile0, @gmag12 and @dev_4m1g0

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

constexpr auto TZ_LENGTH = 49;
const char TZ_VALUES[][TZ_LENGTH] PROGMEM = {"000GMT0", "001GMT0", "002EAT-3", "003CET-1", "004EAT-3", "005GMT0", "006WAT-1", "007GMT0", "008GMT0", "009CAT-2", "010WAT-1", "011CAT-2", "012EET-2", "013<+01>-1", "014CET-1CEST,M3.5.0,M10.5.0/3", "015GMT0", "016GMT0", "017EAT-3", "018EAT-3", "019WAT-1", "020<+01>-1", "021GMT0", "022CAT-2", "023CAT-2", "024SAST-2", "025EAT-3", "026EAT-3", "027CAT-2", "028CAT-2", "029WAT-1", "030WAT-1", "031WAT-1", "032GMT0", "033WAT-1", "034CAT-2", "035CAT-2", "036WAT-1", "037CAT-2", "038SAST-2", "039SAST-2", "040EAT-3", "041GMT0", "042EAT-3", "043WAT-1", "044WAT-1", "045GMT0", "046GMT0", "047WAT-1", "048GMT0", "049EET-2", "050CET-1", "051CAT-2", "052HST10HDT,M3.2.0,M11.1.0", "053AKST9AKDT,M3.2.0,M11.1.0", "054AST4", "055AST4", "056<-03>3", "057<-03>3", "058<-03>3", "059<-03>3", "060<-03>3", "061<-03>3", "062<-03>3", "063<-03>3", "064<-03>3", "065<-03>3", "066<-03>3", "067<-03>3", "068<-03>3", "069AST4", "070<-04>4<-03>,M10.1.0/0,M3.4.0/0", "071EST5", "072<-03>3", "073CST6CDT,M4.1.0,M10.5.0", "074AST4", "075<-03>3", "076CST6", "077AST4", "078<-04>4", "079<-05>5", "080MST7MDT,M3.2.0,M11.1.0", "081MST7MDT,M3.2.0,M11.1.0", "082<-04>4", "083EST5", "084<-04>4", "085<-03>3", "086EST5", "087CST6CDT,M3.2.0,M11.1.0", "088MST7MDT,M4.1.0,M10.5.0", "089CST6", "090MST7", "091<-04>4", "092AST4", "093GMT0", "094PST8PDT,M3.2.0,M11.1.0", "095MST7", "096MST7MDT,M3.2.0,M11.1.0", "097EST5EDT,M3.2.0,M11.1.0", "098AST4", "099MST7MDT,M3.2.0,M11.1.0", "100<-05>5", "101CST6", "102<-03>3", "103MST7", "104AST4ADT,M3.2.0,M11.1.0", "105<-03>3<-02>,M3.5.0/-2,M10.5.0/-1", "106AST4ADT,M3.2.0,M11.1.0", "107EST5EDT,M3.2.0,M11.1.0", "108AST4", "109AST4", "110CST6", "111<-05>5", "112<-04>4", "113AST4ADT,M3.2.0,M11.1.0", "114CST5CDT,M3.2.0/0,M11.1.0/1", "115MST7", "116EST5EDT,M3.2.0,M11.1.0", "117CST6CDT,M3.2.0,M11.1.0", "118EST5EDT,M3.2.0,M11.1.0", "119EST5EDT,M3.2.0,M11.1.0", "120CST6CDT,M3.2.0,M11.1.0", "121EST5EDT,M3.2.0,M11.1.0", "122EST5EDT,M3.2.0,M11.1.0", "123EST5EDT,M3.2.0,M11.1.0", "124MST7MDT,M3.2.0,M11.1.0", "125EST5EDT,M3.2.0,M11.1.0", "126EST5", "127AKST9AKDT,M3.2.0,M11.1.0", "128EST5EDT,M3.2.0,M11.1.0", "129EST5EDT,M3.2.0,M11.1.0", "130AST4", "131<-04>4", "132<-05>5", "133PST8PDT,M3.2.0,M11.1.0", "134AST4", "135<-03>3", "136CST6", "137<-04>4", "138AST4", "139AST4", "140CST6CDT,M3.2.0,M11.1.0", "141MST7MDT,M4.1.0,M10.5.0", "142CST6CDT,M3.2.0,M11.1.0", "143CST6CDT,M4.1.0,M10.5.0", "144AKST9AKDT,M3.2.0,M11.1.0", "145CST6CDT,M4.1.0,M10.5.0", "146<-03>3<-02>,M3.2.0,M11.1.0", "147AST4ADT,M3.2.0,M11.1.0", "148CST6CDT,M4.1.0,M10.5.0", "149<-03>3", "150EST5EDT,M3.2.0,M11.1.0", "151AST4", "152EST5EDT,M3.2.0,M11.1.0", "153EST5EDT,M3.2.0,M11.1.0", "154EST5EDT,M3.2.0,M11.1.0", "155AKST9AKDT,M3.2.0,M11.1.0", "156<-02>2", "157CST6CDT,M3.2.0,M11.1.0", "158CST6CDT,M3.2.0,M11.1.0", "159CST6CDT,M3.2.0,M11.1.0", "160MST7MDT,M3.2.0,M11.1.0", "161EST5", "162EST5EDT,M3.2.0,M11.1.0", "163<-03>3", "164MST7", "165EST5EDT,M3.2.0,M11.1.0", "166AST4", "167<-04>4", "168AST4", "169<-03>3", "170CST6CDT,M3.2.0,M11.1.0", "171CST6CDT,M3.2.0,M11.1.0", "172<-03>3", "173CST6", "174CST6CDT,M3.2.0,M11.1.0", "175<-05>5", "176<-03>3", "177<-04>4<-03>,M9.1.6/24,M4.1.6/24", "178AST4", "179<-03>3", "180<-01>1<+00>,M3.5.0/0,M10.5.0/1", "181AKST9AKDT,M3.2.0,M11.1.0", "182AST4", "183NST3:30NDT,M3.2.0,M11.1.0", "184AST4", "185AST4", "186AST4", "187AST4", "188CST6", "189CST6", "190AST4ADT,M3.2.0,M11.1.0", "191EST5EDT,M3.2.0,M11.1.0", "192PST8PDT,M3.2.0,M11.1.0", "193EST5EDT,M3.2.0,M11.1.0", "194AST4", "195PST8PDT,M3.2.0,M11.1.0", "196PST8PDT,M3.2.0,M11.1.0", "197CST6CDT,M3.2.0,M11.1.0", "198AKST9AKDT,M3.2.0,M11.1.0", "199MST7MDT,M3.2.0,M11.1.0", "200<+08>-8", "201<+07>-7", "202<+10>-10", "203<+11>-11", "204<+05>-5", "205NZST-12NZDT,M9.5.0,M4.1.0/3", "206<-03>3", "207<-03>3", "208<+03>-3", "209<+00>0<+02>-2,M3.5.0/1,M10.5.0/3", "210<+06>-6", "211CET-1CEST,M3.5.0,M10.5.0/3", "212<+03>-3", "213<+06>-6", "214EET-2EEST,M3.5.4/24,M10.5.5/1", "215<+12>-12", "216<+05>-5", "217<+05>-5", "218<+05>-5", "219<+05>-5", "220<+03>-3", "221<+03>-3", "222<+04>-4", "223<+07>-7", "224<+07>-7", "225EET-2EEST,M3.5.0/0,M10.5.0/0", "226<+06>-6", "227<+08>-8", "228<+09>-9", "229<+08>-8", "230<+0530>-5:30", "231EET-2EEST,M3.5.5/0,M10.5.5/0", "232<+06>-6", "233<+09>-9", "234<+04>-4", "235<+05>-5", "236EET-2EEST,M3.5.0/3,M10.5.0/4", "237EET-2EEST,M3.5.5/0,M10.5.6/1", "238EET-2EEST,M3.5.5/0,M10.5.6/1", "239<+07>-7", "240HKT-8", "241<+07>-7", "242<+08>-8", "243WIB-7", "244WIT-9", "245IST-2IDT,M3.4.4/26,M10.5.0", "246<+0430>-4:30", "247<+12>-12", "248PKT-5", "249<+0545>-5:45", "250<+09>-9", "251IST-5:30", "252<+07>-7", "253<+08>-8", "254<+08>-8", "255<+03>-3", "256CST-8", "257<+11>-11", "258WITA-8", "259PST-8", "260<+04>-4", "261EET-2EEST,M3.5.0/3,M10.5.0/4", "262<+07>-7", "263<+07>-7", "264<+06>-6", "265<+05>-5", "266<+07>-7", "267WIB-7", "268KST-9", "269<+03>-3", "270<+05>-5", "271<+03>-3", "272<+11>-11", "273<+05>-5", "274KST-9", "275CST-8", "276<+08>-8", "277<+11>-11", "278CST-8", "279<+05>-5", "280<+04>-4", "281<+0330>-3:30<+0430>,J79/24,J263/24", "282<+06>-6", "283JST-9", "284<+07>-7", "285<+08>-8", "286<+06>-6", "287<+10>-10", "288<+07>-7", "289<+10>-10", "290<+09>-9", "291<+0630>-6:30", "292<+05>-5", "293<+04>-4", "294<-01>1<+00>,M3.5.0/0,M10.5.0/1", "295AST4ADT,M3.2.0,M11.1.0", "296WET0WEST,M3.5.0/1,M10.5.0", "297<-01>1", "298WET0WEST,M3.5.0/1,M10.5.0", "299WET0WEST,M3.5.0/1,M10.5.0", "300GMT0", "301<-02>2", "302<-03>3", "303GMT0", "304ACST-9:30ACDT,M10.1.0,M4.1.0/3", "305AEST-10", "306ACST-9:30ACDT,M10.1.0,M4.1.0/3", "307AEST-10AEDT,M10.1.0,M4.1.0/3", "308ACST-9:30", "309<+0845>-8:45", "310AEST-10AEDT,M10.1.0,M4.1.0/3", "311AEST-10", "312<+1030>-10:30<+11>-11,M10.1.0,M4.1.0", "313AEST-10AEDT,M10.1.0,M4.1.0/3", "314AWST-8", "315AEST-10AEDT,M10.1.0,M4.1.0/3", "316CET-1CEST,M3.5.0,M10.5.0/3", "317CET-1CEST,M3.5.0,M10.5.0/3", "318<+04>-4", "319EET-2EEST,M3.5.0/3,M10.5.0/4", "320CET-1CEST,M3.5.0,M10.5.0/3", "321CET-1CEST,M3.5.0,M10.5.0/3", "322CET-1CEST,M3.5.0,M10.5.0/3", "323CET-1CEST,M3.5.0,M10.5.0/3", "324EET-2EEST,M3.5.0/3,M10.5.0/4", "325CET-1CEST,M3.5.0,M10.5.0/3", "326CET-1CEST,M3.5.0,M10.5.0/3", "327EET-2EEST,M3.5.0,M10.5.0/3", "328CET-1CEST,M3.5.0,M10.5.0/3", "329IST-1GMT0,M10.5.0,M3.5.0/1", "330CET-1CEST,M3.5.0,M10.5.0/3", "331GMT0BST,M3.5.0/1,M10.5.0", "332EET-2EEST,M3.5.0/3,M10.5.0/4", "333GMT0BST,M3.5.0/1,M10.5.0", "334<+03>-3", "335GMT0BST,M3.5.0/1,M10.5.0", "336EET-2", "337EET-2EEST,M3.5.0/3,M10.5.0/4", "338<+03>-3", "339WET0WEST,M3.5.0/1,M10.5.0", "340CET-1CEST,M3.5.0,M10.5.0/3", "341GMT0BST,M3.5.0/1,M10.5.0", "342CET-1CEST,M3.5.0,M10.5.0/3", "343CET-1CEST,M3.5.0,M10.5.0/3", "344CET-1CEST,M3.5.0,M10.5.0/3", "345EET-2EEST,M3.5.0/3,M10.5.0/4", "346<+03>-3", "347CET-1CEST,M3.5.0,M10.5.0/3", "348MSK-3", "349CET-1CEST,M3.5.0,M10.5.0/3", "350CET-1CEST,M3.5.0,M10.5.0/3", "351CET-1CEST,M3.5.0,M10.5.0/3", "352CET-1CEST,M3.5.0,M10.5.0/3", "353EET-2EEST,M3.5.0/3,M10.5.0/4", "354CET-1CEST,M3.5.0,M10.5.0/3", "355<+04>-4", "356CET-1CEST,M3.5.0,M10.5.0/3", "357CET-1CEST,M3.5.0,M10.5.0/3", "358<+04>-4", "359MSK-3", "360CET-1CEST,M3.5.0,M10.5.0/3", "361EET-2EEST,M3.5.0/3,M10.5.0/4", "362CET-1CEST,M3.5.0,M10.5.0/3", "363EET-2EEST,M3.5.0/3,M10.5.0/4", "364CET-1CEST,M3.5.0,M10.5.0/3", "365<+04>-4", "366EET-2EEST,M3.5.0/3,M10.5.0/4", "367CET-1CEST,M3.5.0,M10.5.0/3", "368CET-1CEST,M3.5.0,M10.5.0/3", "369CET-1CEST,M3.5.0,M10.5.0/3", "370EET-2EEST,M3.5.0/3,M10.5.0/4", "371<+04>-4", "372CET-1CEST,M3.5.0,M10.5.0/3", "373CET-1CEST,M3.5.0,M10.5.0/3", "374EET-2EEST,M3.5.0/3,M10.5.0/4", "375CET-1CEST,M3.5.0,M10.5.0/3", "376EAT-3", "377<+06>-6", "378<+07>-7", "379<+0630>-6:30", "380EAT-3", "381<+05>-5", "382<+04>-4", "383<+05>-5", "384<+04>-4", "385EAT-3", "386<+04>-4", "387<+13>-13<+14>,M9.5.0/3,M4.1.0/4", "388NZST-12NZDT,M9.5.0,M4.1.0/3", "389<+11>-11", "390<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45", "391<+10>-10", "392<-06>6<-05>,M9.1.6/22,M4.1.6/22", "393<+11>-11", "394<+13>-13", "395<+13>-13", "396<+12>-12<+13>,M11.2.0,M1.2.3/99", "397<+12>-12", "398<-06>6", "399<-09>9", "400<+11>-11", "401ChST-10", "402HST10", "403<+14>-14", "404<+11>-11", "405<+12>-12", "406<+12>-12", "407<-0930>9:30", "408SST11", "409<+12>-12", "410<-11>11", "411<+11>-11<+12>,M10.1.0,M4.1.0/3", "412<+11>-11", "413SST11", "414<+09>-9", "415<-08>8", "416<+11>-11", "417<+10>-10", "418<-10>10", "419ChST-10", "420<-10>10", "421<+12>-12", "422<+13>-13", "423<+12>-12", "424<+12>-12", "425GMT0", "426GMT0", "427<+01>-1", "428<+02>-2", "429<+03>-3", "430<+04>-4", "431<+05>-5", "432<+06>-6", "433<+07>-7", "434<+08>-8", "435<+09>-9", "436<+10>-10", "437<+11>-11", "438<+12>-12", "439<+13>-13", "440<+14>-14", "441GMT0", "442GMT0", "443<-01>1", "444<-02>2", "445<-03>3", "446<-04>4", "447<-05>5", "448<-06>6", "449<-07>7", "450<-08>8", "451<-09>9", "452<-10>10", "453<-11>11", "454<-12>12", "455UTC0", "456UTC0", "457GMT0", "458UTC0", "459UTC0"};

constexpr auto TZ_NAME_LENGTH = 32;
const char TZ_NAMES[][TZ_NAME_LENGTH] PROGMEM = {"Africa/Abidjan", "Africa/Accra", "Africa/Addis_Ababa", "Africa/Algiers", "Africa/Asmara", "Africa/Bamako", "Africa/Bangui", "Africa/Banjul", "Africa/Bissau", "Africa/Blantyre", "Africa/Brazzaville", "Africa/Bujumbura", "Africa/Cairo", "Africa/Casablanca", "Africa/Ceuta", "Africa/Conakry", "Africa/Dakar", "Africa/Dar_es_Salaam", "Africa/Djibouti", "Africa/Douala", "Africa/El_Aaiun", "Africa/Freetown", "Africa/Gaborone", "Africa/Harare", "Africa/Johannesburg", "Africa/Juba", "Africa/Kampala", "Africa/Khartoum", "Africa/Kigali", "Africa/Kinshasa", "Africa/Lagos", "Africa/Libreville", "Africa/Lome", "Africa/Luanda", "Africa/Lubumbashi", "Africa/Lusaka", "Africa/Malabo", "Africa/Maputo", "Africa/Maseru", "Africa/Mbabane", "Africa/Mogadishu", "Africa/Monrovia", "Africa/Nairobi", "Africa/Ndjamena", "Africa/Niamey", "Africa/Nouakchott", "Africa/Ouagadougou", "Africa/Porto-Novo", "Africa/Sao_Tome", "Africa/Tripoli", "Africa/Tunis", "Africa/Windhoek", "America/Adak", "America/Anchorage", "America/Anguilla", "America/Antigua", "America/Araguaina", "America/Argentina/Buenos_Aires", "America/Argentina/Catamarca", "America/Argentina/Cordoba", "America/Argentina/Jujuy", "America/Argentina/La_Rioja", "America/Argentina/Mendoza", "America/Argentina/Rio_Gallegos", "America/Argentina/Salta", "America/Argentina/San_Juan", "America/Argentina/San_Luis", "America/Argentina/Tucuman", "America/Argentina/Ushuaia", "America/Aruba", "America/Asuncion", "America/Atikokan", "America/Bahia", "America/Bahia_Banderas", "America/Barbados", "America/Belem", "America/Belize", "America/Blanc-Sablon", "America/Boa_Vista", "America/Bogota", "America/Boise", "America/Cambridge_Bay", "America/Campo_Grande", "America/Cancun", "America/Caracas", "America/Cayenne", "America/Cayman", "America/Chicago", "America/Chihuahua", "America/Costa_Rica", "America/Creston", "America/Cuiaba", "America/Curacao", "America/Danmarkshavn", "America/Dawson", "America/Dawson_Creek", "America/Denver", "America/Detroit", "America/Dominica", "America/Edmonton", "America/Eirunepe", "America/El_Salvador", "America/Fortaleza", "America/Fort_Nelson", "America/Glace_Bay", "America/Godthab", "America/Goose_Bay", "America/Grand_Turk", "America/Grenada", "America/Guadeloupe", "America/Guatemala", "America/Guayaquil", "America/Guyana", "America/Halifax", "America/Havana", "America/Hermosillo", "America/Indiana/Indianapolis", "America/Indiana/Knox", "America/Indiana/Marengo", "America/Indiana/Petersburg", "America/Indiana/Tell_City", "America/Indiana/Vevay", "America/Indiana/Vincennes", "America/Indiana/Winamac", "America/Inuvik", "America/Iqaluit", "America/Jamaica", "America/Juneau", "America/Kentucky/Louisville", "America/Kentucky/Monticello", "America/Kralendijk", "America/La_Paz", "America/Lima", "America/Los_Angeles", "America/Lower_Princes", "America/Maceio", "America/Managua", "America/Manaus", "America/Marigot", "America/Martinique", "America/Matamoros", "America/Mazatlan", "America/Menominee", "America/Merida", "America/Metlakatla", "America/Mexico_City", "America/Miquelon", "America/Moncton", "America/Monterrey", "America/Montevideo", "America/Montreal", "America/Montserrat", "America/Nassau", "America/New_York", "America/Nipigon", "America/Nome", "America/Noronha", "America/North_Dakota/Beulah", "America/North_Dakota/Center", "America/North_Dakota/New_Salem", "America/Ojinaga", "America/Panama", "America/Pangnirtung", "America/Paramaribo", "America/Phoenix", "America/Port-au-Prince", "America/Port_of_Spain", "America/Porto_Velho", "America/Puerto_Rico", "America/Punta_Arenas", "America/Rainy_River", "America/Rankin_Inlet", "America/Recife", "America/Regina", "America/Resolute", "America/Rio_Branco", "America/Santarem", "America/Santiago", "America/Santo_Domingo", "America/Sao_Paulo", "America/Scoresbysund", "America/Sitka", "America/St_Barthelemy", "America/St_Johns", "America/St_Kitts", "America/St_Lucia", "America/St_Thomas", "America/St_Vincent", "America/Swift_Current", "America/Tegucigalpa", "America/Thule", "America/Thunder_Bay", "America/Tijuana", "America/Toronto", "America/Tortola", "America/Vancouver", "America/Whitehorse", "America/Winnipeg", "America/Yakutat", "America/Yellowknife", "Antarctica/Casey", "Antarctica/Davis", "Antarctica/DumontDUrville", "Antarctica/Macquarie", "Antarctica/Mawson", "Antarctica/McMurdo", "Antarctica/Palmer", "Antarctica/Rothera", "Antarctica/Syowa", "Antarctica/Troll", "Antarctica/Vostok", "Arctic/Longyearbyen", "Asia/Aden", "Asia/Almaty", "Asia/Amman", "Asia/Anadyr", "Asia/Aqtau", "Asia/Aqtobe", "Asia/Ashgabat", "Asia/Atyrau", "Asia/Baghdad", "Asia/Bahrain", "Asia/Baku", "Asia/Bangkok", "Asia/Barnaul", "Asia/Beirut", "Asia/Bishkek", "Asia/Brunei", "Asia/Chita", "Asia/Choibalsan", "Asia/Colombo", "Asia/Damascus", "Asia/Dhaka", "Asia/Dili", "Asia/Dubai", "Asia/Dushanbe", "Asia/Famagusta", "Asia/Gaza", "Asia/Hebron", "Asia/Ho_Chi_Minh", "Asia/Hong_Kong", "Asia/Hovd", "Asia/Irkutsk", "Asia/Jakarta", "Asia/Jayapura", "Asia/Jerusalem", "Asia/Kabul", "Asia/Kamchatka", "Asia/Karachi", "Asia/Kathmandu", "Asia/Khandyga", "Asia/Kolkata", "Asia/Krasnoyarsk", "Asia/Kuala_Lumpur", "Asia/Kuching", "Asia/Kuwait", "Asia/Macau", "Asia/Magadan", "Asia/Makassar", "Asia/Manila", "Asia/Muscat", "Asia/Nicosia", "Asia/Novokuznetsk", "Asia/Novosibirsk", "Asia/Omsk", "Asia/Oral", "Asia/Phnom_Penh", "Asia/Pontianak", "Asia/Pyongyang", "Asia/Qatar", "Asia/Qyzylorda", "Asia/Riyadh", "Asia/Sakhalin", "Asia/Samarkand", "Asia/Seoul", "Asia/Shanghai", "Asia/Singapore", "Asia/Srednekolymsk", "Asia/Taipei", "Asia/Tashkent", "Asia/Tbilisi", "Asia/Tehran", "Asia/Thimphu", "Asia/Tokyo", "Asia/Tomsk", "Asia/Ulaanbaatar", "Asia/Urumqi", "Asia/Ust-Nera", "Asia/Vientiane", "Asia/Vladivostok", "Asia/Yakutsk", "Asia/Yangon", "Asia/Yekaterinburg", "Asia/Yerevan", "Atlantic/Azores", "Atlantic/Bermuda", "Atlantic/Canary", "Atlantic/Cape_Verde", "Atlantic/Faroe", "Atlantic/Madeira", "Atlantic/Reykjavik", "Atlantic/South_Georgia", "Atlantic/Stanley", "Atlantic/St_Helena", "Australia/Adelaide", "Australia/Brisbane", "Australia/Broken_Hill", "Australia/Currie", "Australia/Darwin", "Australia/Eucla", "Australia/Hobart", "Australia/Lindeman", "Australia/Lord_Howe", "Australia/Melbourne", "Australia/Perth", "Australia/Sydney", "Europe/Amsterdam", "Europe/Andorra", "Europe/Astrakhan", "Europe/Athens", "Europe/Belgrade", "Europe/Berlin", "Europe/Bratislava", "Europe/Brussels", "Europe/Bucharest", "Europe/Budapest", "Europe/Busingen", "Europe/Chisinau", "Europe/Copenhagen", "Europe/Dublin", "Europe/Gibraltar", "Europe/Guernsey", "Europe/Helsinki", "Europe/Isle_of_Man", "Europe/Istanbul", "Europe/Jersey", "Europe/Kaliningrad", "Europe/Kiev", "Europe/Kirov", "Europe/Lisbon", "Europe/Ljubljana", "Europe/London", "Europe/Luxembourg", "Europe/Madrid", "Europe/Malta", "Europe/Mariehamn", "Europe/Minsk", "Europe/Monaco", "Europe/Moscow", "Europe/Oslo", "Europe/Paris", "Europe/Podgorica", "Europe/Prague", "Europe/Riga", "Europe/Rome", "Europe/Samara", "Europe/San_Marino", "Europe/Sarajevo", "Europe/Saratov", "Europe/Simferopol", "Europe/Skopje", "Europe/Sofia", "Europe/Stockholm", "Europe/Tallinn", "Europe/Tirane", "Europe/Ulyanovsk", "Europe/Uzhgorod", "Europe/Vaduz", "Europe/Vatican", "Europe/Vienna", "Europe/Vilnius", "Europe/Volgograd", "Europe/Warsaw", "Europe/Zagreb", "Europe/Zaporozhye", "Europe/Zurich", "Indian/Antananarivo", "Indian/Chagos", "Indian/Christmas", "Indian/Cocos", "Indian/Comoro", "Indian/Kerguelen", "Indian/Mahe", "Indian/Maldives", "Indian/Mauritius", "Indian/Mayotte", "Indian/Reunion", "Pacific/Apia", "Pacific/Auckland", "Pacific/Bougainville", "Pacific/Chatham", "Pacific/Chuuk", "Pacific/Easter", "Pacific/Efate", "Pacific/Enderbury", "Pacific/Fakaofo", "Pacific/Fiji", "Pacific/Funafuti", "Pacific/Galapagos", "Pacific/Gambier", "Pacific/Guadalcanal", "Pacific/Guam", "Pacific/Honolulu", "Pacific/Kiritimati", "Pacific/Kosrae", "Pacific/Kwajalein", "Pacific/Majuro", "Pacific/Marquesas", "Pacific/Midway", "Pacific/Nauru", "Pacific/Niue", "Pacific/Norfolk", "Pacific/Noumea", "Pacific/Pago_Pago", "Pacific/Palau", "Pacific/Pitcairn", "Pacific/Pohnpei", "Pacific/Port_Moresby", "Pacific/Rarotonga", "Pacific/Saipan", "Pacific/Tahiti", "Pacific/Tarawa", "Pacific/Tongatapu", "Pacific/Wake", "Pacific/Wallis", "Etc/GMT", "Etc/GMT-0", "Etc/GMT-1", "Etc/GMT-2", "Etc/GMT-3", "Etc/GMT-4", "Etc/GMT-5", "Etc/GMT-6", "Etc/GMT-7", "Etc/GMT-8", "Etc/GMT-9", "Etc/GMT-10", "Etc/GMT-11", "Etc/GMT-12", "Etc/GMT-13", "Etc/GMT-14", "Etc/GMT0", "Etc/GMT+0", "Etc/GMT+1", "Etc/GMT+2", "Etc/GMT+3", "Etc/GMT+4", "Etc/GMT+5", "Etc/GMT+6", "Etc/GMT+7", "Etc/GMT+8", "Etc/GMT+9", "Etc/GMT+10", "Etc/GMT+11", "Etc/GMT+12", "Etc/UCT", "Etc/UTC", "Etc/Greenwich", "Etc/Universal", "Etc/Zulu"};

constexpr auto BOARD_NAME_LENGTH = 62;
const char BOARD_NAMES[][BOARD_NAME_LENGTH] PROGMEM = 
{
  #if CONFIG_IDF_TARGET_ESP32S3
  "433MHz HELTEC LORA32 V3",
  "Custom ESP32-S3 433MHz SX1278",
  "433 Mhz TTGO T-Beam Sup SX1262 V1.0",
  "EBYTE EoRa-HUB ESP32S3 + LR1121",
  "2.4Ghz LILYGO SX1280",
  "433MHz QRP Labs LightTracker Plus 1.0 SX1268",
  "433MHz HELTEC Wireless Stick V3 SX1262 (64x32 OLED)",
  #elif CONFIG_IDF_TARGET_ESP32C3  
  "433MHz HELTEC LORA32 HT-CT62 SX1262",
  "Custom ESP32-C3 433MHz SX1278",
  #else 
  "433MHz HELTEC WiFi LoRA 32 V1", 
  "863-928MHz HELTEC WiFi LoRA 32 V1", 
  "433MHz HELTEC WiFi LoRA 32 V2", 
  "863-928MHz HELTEC WiFi LoRA 32 V2",
  "433MHz  TTGO LoRa 32 v1",
  "868-915MHz TTGO LoRa 32 v1",
  "433 MHz TTGO LoRA 32 v2",
  "868-915MHz TTGO LoRA 32 v2",
  "433MHz T-BEAM + OLED",
  "868-915MHz T-BEAM + OLED",
  "Custom ESP32 Wroom + SX126x (Crystal)", 
  "TTGO LoRa 32 V2 Modified with module SX126x (crystal)", 
  "Custom ESP32 Wroom + SX126x DRF1268T (TCX0) (5, 2, 26, 13)", 
  "Custom ESP32 Wroom + SX126x DRF1268T (TCX0) (5, 26, 14, 12)",
  "433MHz T-BEAM V1.0 + OLED",
  "433MHz FOSSA 1W Ground Station",
  "868-915MHz FOSSA 1W Ground Station",
  "2.4GHz ESP32 + SX1280",
  "868-915MHzT-BEAM V1.0 + OLED",
  "433MHz LILYGO T3_V1.6.1",
  "868-915MHz LILYGO T3_V1.6.1",
  "868-915MHz LILYGO T3_V1.6.1 TCXO",
  "433 Mhz T-Beam SX1268 V1.0",
#endif
};

constexpr auto BOARD_LENGTH = 3;

#if CONFIG_IDF_TARGET_ESP32S3
const char BOARD_VALUES[][BOARD_LENGTH] PROGMEM = {"0", "1", "2","3","4","5","6" };
#elif CONFIG_IDF_TARGET_ESP32C3
const char BOARD_VALUES[][BOARD_LENGTH] PROGMEM = {"0", "1"  };
#else 
const char BOARD_VALUES[][BOARD_LENGTH] PROGMEM = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20" , "21", "22"};
#endif

// Page title instead of the TinyGS logo image (one request and 3 KB less on every page)
const char PAGE_TITLE_HTML[] PROGMEM = "<div style='font:bold 2em Arial,sans-serif;color:#16A1E7;margin:10px 0 4px'>TinyGS</div>";
// World map on the dashboard, drawn by the browser from the 128x64 bitmap of the OLED (Display/graphics.h,
// earth_bits, base64). The station used to send it as 219 SVG rectangles (about 10 KB, built in one String).
const char WORLDMAP_DRAW_SCRIPT[] PROGMEM = "var WMB='AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA4AB+AAAAAAAAAAAAAAAAwP///wEAAAAABAAAAAAAAACO//8BIAAAADAAAAAAADAQBPD/AQAAEID/AAAAAADQRz/g/wAAAAj7/z8cAMD//8/m4H8AwB/g///////n////x+MHAuD/////////wP///4DBAQB4////////f+D3/z9wAAEAPP//////fx4AAf9/4AMAQDD//////wMDAAD+//MHAOCI//////+BAQAA/P/3DwCA/P//////BwAAAPj//xkAgP///////wMAAADw//8BAID///////8BAAAA8P9/AACA28P9////BAAAAPD/PwAA4ID/+f//PwAAAADw/x8AAOAA/Pv//yMCAAAA4P8fAADAD+D///8nAwAAAMD/BwAA4B/w////BwAAAAAA/wQAAPD///3//wcAAAAAAB4AAAD4/+/z//8HAAAAAAAcAAAA/P/fH///AwAAAAAAGAEAAPz/3x9+vgAAAAAAAPgBAAD8/78PPD4AAAAAAACAAwAA/P+/Axx4AAAAAAAAAAIAAPz//wAIeAAAAAAAAADgAwD4//8DCCAAAAAAAAAA8AcA8P//AwAAEAAAAAAAAOA/AAD4/wEAEAIAAAAAAADwPwAA+P8AAJgDAAAAAAAA+P8AAPh/AACQAwAAAAAAAPj/AwDwPwAAMAAPAAAAAADw/w8A4D8AAAAADgAAAAAA8P8HAOA/AAAAAAAAAAAAAOD/AwDgPwAAAIAAAAAAAADg/wMA8D8CAADwDQAAAAAAgP8DAPAfAwAA+A8AAAAAAID/AwDgDwEAAP4fAAAAAACA/wAA4B8BAAD/PwAAAAAAgH8AAOAPAAAA/j8AAAAAAIA/AADABwAAAP5/AAAAAACAHwAAwAMAAACePwAAAAAAwA8AAAAAAAAAAD4AAAAAAMAHAAAAAAAAAAAcQAAAAADAAwAAAAAAAAAAAEAAAAAAwAEAAAAAAAAAAAAQAAAAAMAAAAAAAAAAAAAAAAAAAADgAAAAAAAAAAAAAAAAAAAAwAAAAAAAAAAAAAAAAAAAAIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIABAAAAAAAAAAAAEAAACA//D//38AAAAAAIADAPD////+////DwAAePD/AwD8/////////wMA+P//HwDw//////////8DAPz//x/A8P//////////AQD+////8////////////wf//////////////////////////////////////////w==';function wmDraw(){var g=document.getElementById('wmland');if(!g)return;var b=atob(WMB),o='';for(var y=0;y<64;y++){var n=0,sx=0;for(var x=0;x<128;x++){var on=(b.charCodeAt(y*16+(x>>3))>>(x&7))&1;if(on){if(!n)sx=x;n++;}if((!on||x==127)&&n){o+='<rect x='+(sx*2+3)+' y='+(y*2+3)+' width='+(n*2)+' height=2></rect>';n=0;}}}g.innerHTML=o;}if(document.readyState=='loading')document.addEventListener('DOMContentLoaded',wmDraw);else wmDraw();";
const char IOTWEBCONF_DASHBOARD_STYLE_INNER[] PROGMEM = "table{margin:20px auto;}h3{text-align:center;}.card{min-height:12em;vertical-align:top;margin:10px;text-align:left;font-family:Arial;border:3px groove;border-radius:0.3rem;display:inline-block;padding:10px;min-width:260px;}td{padding:0 10px;}textarea{resize:vertical;width:100%;margin:0;height:318px;padding:5px;overflow:auto;}#c1{width:98%;padding:5px;}#t1{width:98%}.cl{resize:vertical;height:318px;overflow:auto;margin:0 auto;padding:5px;border:1px solid #999;text-align:left;font-family:monospace;font-size:13px;white-space:pre-wrap;overflow-wrap:anywhere;background:#fff;}.cl div{min-height:1em;padding:0;font-size:inherit;}.cl .hx{background:#f3f3f3;color:#555;border-left:3px solid #2e7d32;padding:3px 6px;margin:2px 0 6px;white-space:pre;overflow-x:auto;}.cl .ha{color:#aaa;}@media(max-width:600px){.cl .ha{display:none;}}@media(max-width:600px){.cl{font-size:11px;}}.cr{color:#c62828;}.cg{color:#2e7d32;}.cgb{color:#2e7d32;font-weight:bold;}.co{color:#e65100;}.cb{color:#1565c0;}.cx{color:#888;}.ct{color:#00838f;font-weight:bold;}.console{display:inline-block;text-align:center;margin:10px 0;width:98%;max-width:1080px;}.G{color:green;}.R{color:red}";
const char IOTWEBCONF_DASHBOARD_BODY_INNER[] PROGMEM   = "<div style='text-align:center;min-width:260px;'>\n";
const char IOTWEBCONF_CONSOLE_BODY_INNER[] PROGMEM  = "<br /><div class='console'><div id='t1' class='cl'></div><form method='get' onsubmit='return f(1);'><input id='c1' placeholder='Enter command' autofocus='' name='c1'><br></form><label style='font-size:0.85em;color:#555'><input type='checkbox' id='snd' onchange='clSnd(this.checked)'>Beep when a packet is received (high: packet, low: CRC error)</label></div>\n";
const char IOTWEBCONF_CONSOLE_SCRIPT[] PROGMEM  = R"~~(var x=null,lt,to,tp,pc='';var sn=0,id=0;
// beep on new packets: the browser lets a page play sound only after a click or touch on it
var ac=null,snd=false,clInit=true;
function clAc(){try{ac=ac||new(window.AudioContext||window.webkitAudioContext)();if(ac.state!='running')ac.resume();}catch(e){}}
function clSnd(on){snd=on;try{localStorage.setItem('tgsSnd',on?'1':'0');}catch(e){}if(on){clAc();clBeep(1);}}
function clBeep(ok){if(!snd||!ac)return;try{if(ac.state!='running')ac.resume();var t=ac.currentTime,o=ac.createOscillator(),g=ac.createGain();o.type='sine';o.frequency.setValueAtTime(ok?880:330,t);if(ok)o.frequency.setValueAtTime(1320,t+0.12);
 g.gain.setValueAtTime(0.0001,t);g.gain.exponentialRampToValueAtTime(0.3,t+0.01);g.gain.exponentialRampToValueAtTime(0.0001,t+(ok?0.3:0.4));o.connect(g);g.connect(ac.destination);o.start(t);o.stop(t+0.45);}catch(e){}}
function clSndInit(){var on=false;try{on=localStorage.getItem('tgsSnd')=='1';}catch(e){}var c=document.getElementById('snd');if(c)c.checked=on;snd=on;
 var u=function(){if(snd)clAc();};document.addEventListener('click',u);document.addEventListener('touchstart',u);}
function clC(l){var m=l.replace(/^(\d{4}-\d\d-\d\d )?\d\d:\d\d:\d\d |^\(\+\d+s\) /,'');
 if(/^Station options saved/.test(m))return '';
 if(/CRC error|Error CRC|ERROR|CRASH|BROWNOUT|Unable to|[Ff]ailed|not switching to|turned down/.test(m))return 'cr';
 if(/^CRC fixed/.test(m))return 'ct';
 var rc=m.match(/Received CRC: (\w+) Calculated CRC: (\w+)/);if(rc)return rc[1]==rc[2]?'cg':'cr';
 if(/^Packet \(/.test(m))return 'cgb';
 if(/Starting to listen to (?!Waiting)|^Switching from|^Leaving .* for |^Taking up|^Going on with|Connected to MQTT/.test(m))return 'cg';
 if(/LOW|[Ll]ow battery|protection|Loop task stack|not taken up|not followed|Restart requested|Attempting MQTT|Last restart: (?!power on|restart by)/.test(m))return 'co';
 if(/RSSI:|SNR:|Frequency error:|\] Satellite: /.test(m))return 'cb';
 if(/^([0-9A-F]{2} ){4}|^-{10}|^!\w - |Controls/.test(m))return 'cx';
 return '';}
// packet hex dumps: one block without the time stamps and the dashed lines around them
function clAdd(t,l){var m=l.replace(/^(\d{4}-\d\d-\d\d )?\d\d:\d\d:\d\d |^\(\+\d+s\) /,''),d;
 if(/^-{20,}\s*$/.test(m))return;
 var hx=m.match(/^((?:[0-9A-F]{2} ){1,16})\s*(.*)$/);
 if(hx&&/^([0-9A-F]{2} ){4}|^([0-9A-F]{2} ){1,3} {2,}|^([0-9A-F]{2} ?){1,3}$/.test(m)){var b=t.lastChild;if(!b||b.className!='hx'){b=document.createElement('div');b.className='hx';t.appendChild(b);}
  d=document.createElement('div');d.innerHTML='<span>'+clE((hx[1].trim()+'                                                ').substr(0,47))+'</span><span class="ha">  '+clE(hx[2])+'</span>';b.appendChild(d);return;}
 var k=clC(l);d=document.createElement('div');if(k)d.className=k;d.textContent=l;t.appendChild(d);}
function clE(s){return s.replace(/&/g,'&amp;').replace(/</g,'&lt;');}
function f(p){var c,o='',t;clearTimeout(lt);if(p!=1&&document.hidden){lt=setTimeout(f,2345);return false;}t=document.getElementById('t1');if(p==1){c=document.getElementById('c1');o='&c1='+encodeURIComponent(c.value);c.value='';t.scrollTop=99999;sn=t.scrollTop;}
 if(x!=null&&x.readyState>0&&x.readyState<4&&p!=1){lt=setTimeout(f,2345);return false;}
 if(t.scrollTop+t.clientHeight>=t.scrollHeight-40||sn==0){if(x!=null){x.abort();}x=new XMLHttpRequest();x.timeout=20000;x.onreadystatechange=function(){if(x.readyState==4&&x.status==200){var z,a=x.responseText;id=a.substr(0,a.indexOf('\n'));z=a.substr(a.indexOf('\n')+1);
  if(z.length>0){var ls=z.split('\n');if(ls[ls.length-1]=='')ls.pop();var pk=0,ce=0;for(var i=0;i<ls.length;i++){if(/ Packet \(/.test(' '+ls[i].replace(/^(\d{4}-\d\d-\d\d )?\d\d:\d\d:\d\d /,'')))pk++;else if(/CRC error|Error CRC/.test(ls[i]))ce++;try{clAdd(t,ls[i]);}catch(e){var d=document.createElement('div');d.textContent=ls[i];t.appendChild(d);}}
  if(!clInit){if(pk)clBeep(1);else if(ce)clBeep(0);}while(t.childNodes.length>800)t.removeChild(t.firstChild);}
  clInit=false;t.scrollTop=99999;sn=1;}};x.open('GET','cs?c2='+id+o,true);x.send();}lt=setTimeout(f,2345);return false;}
if(document.readyState=='loading')document.addEventListener('DOMContentLoaded',function(){clSndInit();f();});else{clSndInit();f();})~~";
const char ADVANCED_CONFIG_SCRIPT[] PROGMEM = 
    "function setup_click(eid){var ec=document.getElementById(eid);ec.onclick=function(){editElementDict(ec);};}" 
    "function dictTable(dict){var tb = '<table id=""current-table"" rules=""all"" style=""background-color:#f0f0f0;border:1px solid black;"">';for(const [key, value] of Object.entries(dict)) { var valuestr=value; if (typeof value =='string') {valuestr='&quot;'+value+'&quot;'}; tb += '<tr><td style=""padding:2px 2px 2px 2px;"">' + key + '</td><td><input id=""d-' + key + '"" type=""text"" 255 placeholder=\"' + valuestr + '\" value=\"' + valuestr + '\" style=""padding:2px 2px 2px 2px;""><div class=""em""></div></input></td></tr>'; } tb += '</table>'; return tb; }"
    "function tableDictString(tbl){var ts = '{'; for (let i=0; i < tbl.rows.length; i++) {var row=tbl.rows[i]; var rowid=row.innerText.replace( /[\\t\\r\\n]+/gm, '' ); ts+='\"'+rowid+'\":'+document.getElementById('d-' + rowid).value+','}; ts=ts.slice(0, -1)+'}'; return ts;}"
    "function tableDoneHandler(btn){var tbd=document.getElementById('current-table'); var ds=tableDictString(tbd); current_ctrl.value=ds; document.getElementById('dt-' + current_id).remove(); current_ctrl=null; current_id=null; }" 
    "function editElementDict(ed){if (current_ctrl===null){var ph=ed.getAttribute('placeholder'); var dstring = ed.value!='' ? ed.value : ph; if(dstring !== ''){ current_id=ed.id; var dict = JSON.parse(dstring); var tblhtml = '<div id=""dt-' + current_id + '"">' + dictTable(dict) + '<input type=""button"" value=""Done ' + current_id + '"" onclick=""tableDoneHandler()"" style=""height:35px;width:100px;background-color:lightblue;""></div>'; ed.insertAdjacentHTML('afterend', tblhtml); current_ctrl=ed; } } }"
    "var current_id, current_ctrl=null; window.addEventListener('load', function() {setup_click('board_template'); setup_click('modem_startup');});";
// Battery history chart on the dashboard (boards with a battery reading, see Battery.cpp). Data comes from BATTERY_URL.
const char BATTERY_HISTORY_SCRIPT[] PROGMEM = R"~~(var bh={d:null,r:'full'};
function bh2(n){return ('0'+n).slice(-2);}
function bhT(t,dt){var d=new Date(t*1000);var s=bh2(d.getHours())+':'+bh2(d.getMinutes());return dt?bh2(d.getDate())+'.'+bh2(d.getMonth()+1)+' '+s:s;}
function bhDur(s){s=Math.max(0,Math.round(s/60));var h=Math.floor(s/60),m=s%60;return (h?h+'h ':'')+m+'m';}
function bhSel(p,r){
 if(!p.length)return{p:[],n:'No history yet: the first point is recorded a few minutes after the clock is synced.'};
 var now=p[p.length-1][0];
 if(r=='full'){var i=-1;for(var k=p.length-1;k>=0;k--){if(p[k][1]>=4150){i=k;break;}}
  if(i<0)return{p:p,n:'No full charge (4.15 V or more) in the last 7 days, showing everything.'};
  if(i==p.length-1)return{p:p.filter(function(x){return x[0]>=now-6*3600;}),n:'The battery is full or charging now, showing the last 6 h.'};
  var j=i,m=i;while(j>0&&p[j-1][1]>=4150){j--;if(p[j][1]>=p[m][1])m=j;}
  return{p:p.slice(m),n:''};}
 var h=parseInt(r);return{p:p.filter(function(x){return x[0]>=now-h*3600;}),n:''};}
function bhDraw(){
 var el=document.getElementById('bhsvg');if(!el||!bh.d)return;
 var bs=document.querySelectorAll('#bhbtn button');for(var b=0;b<bs.length;b++){bs[b].style.opacity=bs[b].getAttribute('data-r')==bh.r?'1':'0.5';}
 var s=bhSel(bh.d.p,bh.r),p=s.p,W=600,H=280,L=58,R=58,T=22,B=40,pw=W-L-R,ph=H-T-B,vmin=3.2,vmax=4.3;
 var o='<rect x="'+L+'" y="'+T+'" width="'+pw+'" height="'+ph+'" fill="none" stroke="#ccc"/>';
 for(var v=3.2;v<4.31;v+=0.2){var y=T+ph-(v-vmin)/(vmax-vmin)*ph;o+='<line x1="'+L+'" x2="'+(L+pw)+'" y1="'+y+'" y2="'+y+'" stroke="#eee"/><text x="'+(L-6)+'" y="'+(y+6)+'" text-anchor="end" fill="#1f6feb">'+v.toFixed(1)+'</text>';}
 for(var q=0;q<=100;q+=25){var y2=T+ph-q/100*ph;o+='<text x="'+(L+pw+6)+'" y="'+(y2+6)+'" fill="#c0601a">'+q+'%</text>';}
 o+='<text x="'+L+'" y="'+(T-6)+'" fill="#1f6feb">V</text><text x="'+(L+pw)+'" y="'+(T-6)+'" text-anchor="end" fill="#c0601a">%</text>';
 var sum='';
 if(p.length){
  var t0=p[0][0],t1=p[p.length-1][0];if(t1==t0)t1=t0+1;var dt=(t1-t0)>20*3600,gap=3*bh.d.iv;
  var nk=(t1-t0)<600?0:(dt?2:4);for(var k=0;k<=nk;k++){var tt=nk?t0+(t1-t0)*k/nk:t0,x=nk?L+pw*k/nk:L;o+='<text x="'+x+'" y="'+(H-12)+'" text-anchor="'+(k==0?'start':k==nk?'end':'middle')+'">'+bhT(tt,dt)+'</text>';}
  var pv='',pp='';
  for(var i=0;i<p.length;i++){var x2=L+(p[i][0]-t0)/(t1-t0)*pw,yv=T+ph-(Math.min(vmax,Math.max(vmin,p[i][1]/1000))-vmin)/(vmax-vmin)*ph,yp=T+ph-p[i][2]/100*ph,c=(i==0||p[i][0]-p[i-1][0]>gap)?'M':'L';
   pv+=c+x2.toFixed(1)+' '+yv.toFixed(1);pp+=c+x2.toFixed(1)+' '+yp.toFixed(1);}
  o+='<path d="'+pp+'" fill="none" stroke="#c0601a" stroke-width="1.5" stroke-dasharray="5 3"/><path d="'+pv+'" fill="none" stroke="#1f6feb" stroke-width="2"/>';
  var a=p[0],z=p[p.length-1],d=z[0]-a[0],dp=z[2]-a[2];
  sum='From <b>'+(a[1]/1000).toFixed(2)+' V ('+a[2]+'%)</b> at '+bhT(a[0],true)+' to <b>'+(z[1]/1000).toFixed(2)+' V ('+z[2]+'%)</b> at '+bhT(z[0],true)+': ';
  if(d>0){sum+=(dp>=0?'+':'')+dp+'% in '+bhDur(d);var rt=dp/(d/3600);
   if(d>=3600){sum+=' ('+(rt>=0?'+':'')+rt.toFixed(1)+'%/h)';if(bh.r=='full'&&rt<-0.1&&z[2]>0)sum+=', about '+bhDur(z[2]/-rt*3600)+' left at this rate';}}
  else sum+='only one point so far';
  sum+='.';}
 el.innerHTML=o;
 document.getElementById('bhsum').innerHTML=(s.n?'<i>'+s.n+'</i><br>':'')+sum;}
function bhSet(r){bh.r=r;bhDraw();return false;}
// loaded at the start and every 30 min, not while the page is hidden (then as soon as it is shown again)
function bhLoad(){bh.at=Date.now();var x=new XMLHttpRequest();x.onreadystatechange=function(){if(x.readyState==4&&x.status==200){try{bh.d=JSON.parse(x.responseText);bhDraw();}catch(e){}}};x.open('GET','bat',true);x.send();}
function bhTick(){if(!document.hidden&&(!bh.at||Date.now()-bh.at>1800000))bhLoad();}
window.addEventListener('load',function(){bhLoad();setInterval(bhTick,30000);});document.addEventListener('visibilitychange',bhTick);)~~";
const char BATTERY_HISTORY_BLOCK[] PROGMEM = R"~~(<div style="max-width:640px;margin:10px auto;border:3px groove;border-radius:0.3rem;padding:10px;font-family:Arial;"><h3>Battery history</h3><div id="bhbtn"><button data-r="full" onclick="return bhSet('full')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">Since full</button><button data-r="6" onclick="return bhSet('6')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">6 h</button><button data-r="24" onclick="return bhSet('24')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">24 h</button><button data-r="48" onclick="return bhSet('48')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">48 h</button><button data-r="168" onclick="return bhSet('168')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">7 d</button></div><svg id="bhsvg" viewBox="0 0 600 280" style="width:100%;height:auto;font-size:18px;font-family:Arial;"></svg><div id="bhsum" style="font-size:0.9em;text-align:left;"></div><div style="font-size:0.8em;color:#666;text-align:left;">Blue: voltage (left axis). Orange, dashed: estimated charge (right axis). One point every 30 min, last 7 days.</div></div>)~~";
// Station performance on the dashboard (noise floor chart, packets per day, next passes, last packets). Data from PERF_URL.
const char PERF_SCRIPT[] PROGMEM = R"~~(var pf={d:null,r:'24',sd:0,sm:0};
function pfSum(k){pf.sd=k;pfTables();return false;}
function pfMore(){pf.sm=pf.sm?0:1;pfTables();return false;}
function pf2(n){return ('0'+n).slice(-2);}
function pfT(t,dt){var d=new Date(t*1000);var s=pf2(d.getHours())+':'+pf2(d.getMinutes());return dt?pf2(d.getDate())+'.'+pf2(d.getMonth()+1)+' '+s:s;}
function pfDur(s){s=Math.max(0,Math.round(s/60));var h=Math.floor(s/60),m=s%60;return (h?h+'h ':'')+m+'m';}
function pfEsc(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;');}
function pfNoise(){
 var el=document.getElementById('pfsvg');if(!el||!pf.d)return;
 var bs=document.querySelectorAll('#pfbtn button');for(var b=0;b<bs.length;b++){bs[b].style.opacity=bs[b].getAttribute('data-r')==pf.r?'1':'0.5';}
 var all=pf.d.noise,now=all.length?all[all.length-1][0]:0,h=parseInt(pf.r),p=all.filter(function(x){return x[0]>=now-h*3600&&x[1]!=0;});
 var W=600,H=240,L=58,R=20,T=22,B=40,pw=W-L-R,ph=H-T-B;
 if(!p.length){el.innerHTML='<text x="300" y="120" text-anchor="middle" fill="#666">No noise floor data yet</text>';document.getElementById('pfnsum').innerHTML='';return;}
 var mn=1e9,mx=-1e9,sum=0;for(var i=0;i<p.length;i++){var v=p[i][1]/10;mn=Math.min(mn,v);mx=Math.max(mx,v);sum+=v;}
 var lo=Math.floor((mn-1)/5)*5,hi=Math.ceil((mx+1)/5)*5;if(hi-lo<10){lo-=5;hi+=5;}
 var o='<rect x="'+L+'" y="'+T+'" width="'+pw+'" height="'+ph+'" fill="none" stroke="#ccc"/>';
 var st=(hi-lo)>20?10:5;
 for(var v2=lo;v2<=hi;v2+=st){var y=T+ph-(v2-lo)/(hi-lo)*ph;o+='<line x1="'+L+'" x2="'+(L+pw)+'" y1="'+y+'" y2="'+y+'" stroke="#eee"/><text x="'+(L-6)+'" y="'+(y+6)+'" text-anchor="end" fill="#2a7d2e">'+v2+'</text>';}
 o+='<text x="'+L+'" y="'+(T-6)+'" fill="#2a7d2e">dBm</text>';
 var t0=p[0][0],t1=p[p.length-1][0];if(t1==t0)t1=t0+1;var dt=(t1-t0)>20*3600,nk=(t1-t0)<600?0:(dt?2:4),gap=3*pf.d.iv;
 for(var k=0;k<=nk;k++){var tt=nk?t0+(t1-t0)*k/nk:t0,x=nk?L+pw*k/nk:L;o+='<text x="'+x+'" y="'+(H-12)+'" text-anchor="'+(k==0?'start':k==nk?'end':'middle')+'">'+pfT(tt,dt)+'</text>';}
 var d='';for(var j=0;j<p.length;j++){var x2=L+(p[j][0]-t0)/(t1-t0)*pw,y2=T+ph-(p[j][1]/10-lo)/(hi-lo)*ph;d+=((j==0||p[j][0]-p[j-1][0]>gap)?'M':'L')+x2.toFixed(1)+' '+y2.toFixed(1);}
 o+='<path d="'+d+'" fill="none" stroke="#2a7d2e" stroke-width="2"/>';
 el.innerHTML=o;
 document.getElementById('pfnsum').innerHTML='Average <b>'+(sum/p.length).toFixed(1)+' dBm</b>, lowest '+mn.toFixed(1)+', highest '+mx.toFixed(1)+' dBm. Lower is better: a rise means local interference.';}
function pfTables(){
 var d=pf.d;if(!d)return;
 var days=d.days,today=days.length?days[days.length-1]:null,nowD=new Date(),ymd=nowD.getFullYear()*10000+(nowD.getMonth()+1)*100+nowD.getDate();
 var tOk=0,tBad=0,wOk=0,wBad=0;
 for(var i=0;i<days.length;i++){var dd=days[i];var dy=new Date(Math.floor(dd[0]/10000),Math.floor(dd[0]/100)%100-1,dd[0]%100);if((nowD-dy)/86400000<7){wOk+=dd[1];wBad+=dd[2];}if(dd[0]==ymd){tOk=dd[1];tBad=dd[2];}}
 var s='<table class="pft"><tr><th></th><th>Packets</th><th>CRC errors</th></tr><tr><td>Today</td><td>'+tOk+'</td><td>'+tBad+'</td></tr><tr><td>Last 7 days</td><td>'+wOk+'</td><td>'+wBad+'</td></tr></table>';
 if(days.length){s+='<div style="font-size:0.8em;color:#666">Packets per day (day of month):</div><div class="pfbars">';var mxd=1;for(var i2=0;i2<days.length;i2++)mxd=Math.max(mxd,days[i2][1]+days[i2][2]);
  for(var i3=Math.max(0,days.length-14);i3<days.length;i3++){var e=days[i3],tot=e[1]+e[2],hgt=Math.round(tot/mxd*60);s+='<div class="pfbar" title="'+tot+' packets"><div style="height:'+(60-hgt)+'px"></div><div style="height:'+hgt+'px;background:#16A1E7"></div><span>'+(e[0]%100)+'</span><span>'+tot+'</span></div>';}
  s+='</div>';}
 var sm=d.sum||[];if(sm.length){var si=pf.sd&&sm[1]&&sm[1][1].length?1:0,sd=sm[si],rows=sd[1].slice().sort(function(a,b){var oa=a[0]=='others',ob=b[0]=='others';return oa!=ob?(oa?1:-1):(b[1]-a[1])||(b[2]-a[2]);}),bst='width:auto;line-height:1.6rem;font-size:0.85rem;padding:0 10px;margin:2px;';
  s+='<div style="margin-top:8px"><button onclick="return pfSum(0)" style="'+bst+'opacity:'+(si?'0.5':'1')+'">Today</button>'+(sm[1]&&sm[1][1].length?'<button onclick="return pfSum(1)" style="'+bst+'opacity:'+(si?'1':'0.5')+'">Yesterday</button>':'')+'</div><div style="font-size:0.8em;color:#666">'+(si?'Yesterday':'Today')+' by satellite ('+Math.floor(sd[0]/10000)+'-'+('0'+Math.floor(sd[0]/100)%100).slice(-2)+'-'+('0'+sd[0]%100).slice(-2)+', local time; all Tianqi satellites in one row; packets dropped by the satellite filter included):</div>';
  if(!rows.length)s+='<div style="color:#666">No packet yet.</div>';
  else{s+='<div style="overflow-x:auto"><table class="pft pfs" style="font-size:0.8em"><tr><th>Satellite</th><th>Good<br>CRC</th><th>CRC<br>errors</th><th>SNR<br>avg</th><th>SNR<br>best</th><th>Max<br>el.</th></tr>';var lim=pf.sm?rows.length:Math.min(16,rows.length);
  for(var sj=0;sj<lim;sj++){var w=rows[sj];s+='<tr><td>'+pfEsc(w[0])+'</td><td>'+w[1]+'</td><td>'+w[2]+'</td><td>'+(w[1]?(w[3]/10).toFixed(1):'-')+'</td><td>'+(w[1]?(w[4]/10).toFixed(1):'-')+'</td><td>'+(w[5]>-90?w[5]+'&deg;':'-')+'</td></tr>';}
  s+='</table></div>';if(rows.length>16)s+='<button onclick="return pfMore()" style="'+bst+'">'+(pf.sm?'Less':'More ('+(rows.length-16)+')')+'</button>';}}
 document.getElementById('pfstats').innerHTML=s;
 var ps=d.passes,n=Math.floor(Date.now()/1000),pp='<div><b>Next passes of '+pfEsc(d.sat)+'</b></div>';
 if(!ps.length)pp+='<div style="color:#666">No pass in the next 24 h (or no orbit data for this satellite).</div>';
 else{pp+='<table class="pft"><tr><th>Start</th><th>Duration</th><th>Max elevation</th></tr>';for(var q=0;q<ps.length;q++){var a=ps[q];pp+='<tr><td>'+(a[0]<=n+60&&(a[1]==0||a[1]>n)?'<b>now</b>':pfT(a[0],true))+'</td><td>'+(a[1]?pfDur(a[1]-a[0]):'-')+'</td><td>'+a[2]+'&deg; at '+pfT(a[3],false)+'</td></tr>';}pp+='</table>';}
 document.getElementById('pfpass').innerHTML=pp;
 var pk=d.pk,t='<div><b>Last packets</b></div>';
 if(!pk.length)t+='<div style="color:#666">No packet received yet.</div>';
 else{t+='<div style="overflow-x:auto"><table class="pft" style="font-size:0.8em"><tr><th>Time</th><th>Satellite</th><th>RSSI</th><th>SNR</th><th>&Delta;f (Hz)</th><th>CRC</th></tr>';var td=new Date().toDateString();
  for(var r=0;r<Math.min(pk.length,20);r++){var k2=pk[r];t+='<tr><td>'+pfT(k2[0],new Date(k2[0]*1000).toDateString()!=td)+'</td><td>'+pfEsc(k2[1])+'</td><td>'+(k2[2]/10).toFixed(1)+'</td><td>'+(k2[3]/10).toFixed(1)+'</td><td>'+k2[4]+'</td><td title="'+k2[5]+' bytes">'+(k2[6]?'<span class="R">error</span>':'<span class="G">ok</span>')+'</td></tr>';}
  t+='</table></div>';}
 document.getElementById('pfpk').innerHTML=t;
 var lg=d.log||[0,0];document.getElementById('pflog').innerHTML='<div><b>Packet log</b></div><div style="font-size:0.9em">'+lg[0]+' packets stored ('+Math.round(lg[1]/1024)+' KB), including CRC errors and filtered packets, with the raw bytes. The oldest are dropped when it is full'+(lg[4]?' ('+Math.round(lg[4]/1024)+' KB)':'')+', so it never fills the flash.'+(lg[3]?' Flash storage: '+Math.round(lg[2]/1024)+' of '+Math.round(lg[3]/1024)+' KB used (packet log, battery history, statistics).':'')+'</div><a href="packets.csv?h=24"><button style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 12px;margin:6px 4px;">Download CSV, last 24 h</button></a><a href="packets.csv"><button style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 12px;margin:6px 4px;">All</button></a><form method="post" action="packets-clear" style="display:inline" onsubmit="return confirm(\'Delete all stored packets?\')"><button type="submit" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 12px;margin:6px 4px;background-color:#999;">Clear</button></form>';}
// WiFi signal at the station: average (blue), lowest (light, dashed); red marks: the WiFi was disconnected
function pfWifi(){
 var el=document.getElementById('pfwsvg');if(!el||!pf.d)return;
 var all=pf.d.noise,now=all.length?all[all.length-1][0]:0,h=parseInt(pf.r),p=all.filter(function(x){return x[0]>=now-h*3600&&(x[2]!=0||x[3]==-128);});
 var W=600,H=200,L=58,R=20,T=22,B=40,pw=W-L-R,ph=H-T-B,sm=document.getElementById('pfwsum');
 if(!p.length){el.innerHTML='<text x="300" y="100" text-anchor="middle" fill="#666">No WiFi signal data yet</text>';sm.innerHTML='';return;}
 var mn=0,mx=-200,sum=0,n=0,lost=0;for(var i=0;i<p.length;i++){if(p[i][2]){sum+=p[i][2];n++;mx=Math.max(mx,p[i][2]);}if(p[i][3]==-128)lost++;else if(p[i][3])mn=Math.min(mn,p[i][3]);if(p[i][2])mn=Math.min(mn,p[i][2]);}
 if(!n){mn=-90;mx=-50;}
 var lo=Math.floor((mn-1)/10)*10,hi=Math.ceil((mx+1)/10)*10;if(hi-lo<20)lo=hi-20;
 var o='<rect x="'+L+'" y="'+T+'" width="'+pw+'" height="'+ph+'" fill="none" stroke="#ccc"/>';
 for(var v=lo;v<=hi;v+=10){var y=T+ph-(v-lo)/(hi-lo)*ph;o+='<line x1="'+L+'" x2="'+(L+pw)+'" y1="'+y+'" y2="'+y+'" stroke="#eee"/><text x="'+(L-6)+'" y="'+(y+6)+'" text-anchor="end" fill="#1565c0">'+v+'</text>';}
 o+='<text x="'+L+'" y="'+(T-6)+'" fill="#1565c0">dBm</text>';
 var t0=p[0][0],t1=p[p.length-1][0];if(t1==t0)t1=t0+1;var dt=(t1-t0)>20*3600,nk=(t1-t0)<600?0:(dt?2:4),gap=3*pf.d.iv;
 for(var k=0;k<=nk;k++){var tt=nk?t0+(t1-t0)*k/nk:t0,x=nk?L+pw*k/nk:L;o+='<text x="'+x+'" y="'+(H-12)+'" text-anchor="'+(k==0?'start':k==nk?'end':'middle')+'">'+pfT(tt,dt)+'</text>';}
 var X=function(t){return (L+(t-t0)/(t1-t0)*pw).toFixed(1);},Y=function(v){return (T+ph-(Math.max(lo,v)-lo)/(hi-lo)*ph).toFixed(1);};
 var da='',dm='',pa=0,pm=0;for(var j=0;j<p.length;j++){var q=p[j];
  if(q[2]){da+=((!pa||q[0]-pa>gap)?'M':'L')+X(q[0])+' '+Y(q[2]);pa=q[0];}
  if(q[3]&&q[3]!=-128){dm+=((!pm||q[0]-pm>gap)?'M':'L')+X(q[0])+' '+Y(q[3]);pm=q[0];}
  if(q[3]==-128)o+='<line x1="'+X(q[0])+'" x2="'+X(q[0])+'" y1="'+T+'" y2="'+(T+ph)+'" stroke="#c62828" stroke-width="2" opacity="0.6"/>';}
 o+='<path d="'+dm+'" fill="none" stroke="#90caf9" stroke-width="1.5" stroke-dasharray="4 3"/><path d="'+da+'" fill="none" stroke="#1565c0" stroke-width="2"/>';
 el.innerHTML=o;
 sm.innerHTML=(n?'Average <b>'+(sum/n).toFixed(0)+' dBm</b>, lowest '+mn+' dBm. ':'')+(lost?'<span class="R">WiFi disconnected in '+lost+' interval'+(lost>1?'s':'')+' (red).</span> ':'No disconnect. ')+'About -70 dBm or better is good; below -75 dBm pages and updates get slow.';}
function pfRange(){return parseInt(pf.r)<=24?24:168;}
function pfLoad(){if(pf.busy)return;pf.busy=1;pf.at=Date.now();var r=pfRange(),x=new XMLHttpRequest();x.onreadystatechange=function(){if(x.readyState==4){pf.busy=0;if(x.status==200){try{pf.d=JSON.parse(x.responseText);pf.lr=r;pfNoise();pfWifi();pfTables();}catch(e){}}}};x.open('GET','perf?r='+r,true);x.send();}
function pfSet(r){pf.r=r;if(pfRange()!=pf.lr)pfLoad();else{pfNoise();pfWifi();}return false;}
// every 5 min while the page is shown (the station sends the 24 h or 7 day points again each time)
function pfTick(){if(!document.hidden&&(!pf.at||Date.now()-pf.at>300000))pfLoad();}
window.addEventListener('load',function(){pfLoad();setInterval(pfTick,30000);});document.addEventListener('visibilitychange',pfTick);)~~";
const char PERF_BLOCK[] PROGMEM = R"~~(<style>.pft{margin:6px auto;border-collapse:collapse;font-size:0.85em;}.pft td,.pft th{padding:2px 6px;text-align:left;white-space:nowrap;}.pft tr:nth-child(even){background:#f3f3f3;}.pfbars{display:flex;justify-content:center;gap:2px;margin:8px 0;font-size:0.65em;}.pfbar{display:flex;flex-direction:column;align-items:center;flex:1 1 0;min-width:0;max-width:34px;}.pfbar div{width:70%;}.pfbar span{white-space:nowrap;}.pfsec{margin-top:12px;}.pfs td,.pfs th{padding:2px 4px;text-align:right;}.pfs td:first-child,.pfs th:first-child{text-align:left;white-space:normal;overflow-wrap:anywhere;max-width:7.5em;}</style>
<div style="max-width:640px;margin:10px auto;border:3px groove;border-radius:0.3rem;padding:10px;font-family:Arial;"><h3>Station performance</h3><div><b>Noise floor</b></div><div id="pfbtn"><button data-r="6" onclick="return pfSet('6')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">6 h</button><button data-r="24" onclick="return pfSet('24')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">24 h</button><button data-r="48" onclick="return pfSet('48')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">48 h</button><button data-r="168" onclick="return pfSet('168')" style="width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 10px;margin:2px;">7 d</button></div><svg id="pfsvg" viewBox="0 0 600 240" style="width:100%;height:auto;font-size:18px;font-family:Arial;"></svg><div id="pfnsum" style="font-size:0.9em;text-align:left;"></div><div style="margin-top:12px"><b>WiFi signal</b></div><svg id="pfwsvg" viewBox="0 0 600 200" style="width:100%;height:auto;font-size:18px;font-family:Arial;"></svg><div id="pfwsum" style="font-size:0.9em;text-align:left;"></div><div id="pfstats" class="pfsec"></div><div id="pfpass" class="pfsec"></div><div id="pfpk" class="pfsec"></div><div id="pflog" class="pfsec"></div><div style="font-size:0.8em;color:#666;text-align:left;margin-top:8px;">Noise floor and WiFi signal: sampled every minute; 5 min points for the last 24 h, 30 min points for 7 days (48 h and 7 d). Packets: last 50 and packets per day for 14 days; all received packets are also kept in the packet log. Passes: next 24 h of the current satellite, from its orbit data.</div></div>)~~";
// Satellite selection card on the dashboard: sky plot and table of the satellite listened to and the turned-down
// assignments kept in memory (smart satellite selection). Data from SELECTION_URL, every 10 s.
const char SEL_SCRIPT[] PROGMEM = R"~~(var sl={d:null};
var SLD=['N','NE','E','SE','S','SW','W','NW'];
function slEsc(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;');}
function slDir(a){return SLD[Math.round(((a%360)+360)%360/45)%8];}
function slW(d,az,el){if(el<d.minel)return 0;var a=((az%360)+360)%360/45,i=Math.floor(a)%8,f=a-Math.floor(a),w=(d.dw[i]*(1-f)+d.dw[(i+1)%8]*f)/100;
 if(el>=d.fullel)return 1;if(el>d.fullel-15)w=w+(1-w)*(el-(d.fullel-15))/15;return w;}
function slXY(az,el){var r=110*(90-Math.max(0,el))/90,a=az*Math.PI/180;return [130+r*Math.sin(a),130-r*Math.cos(a)];}
function slDraw(){
 var d=sl.d,el=document.getElementById('slsvg');if(!d||!el)return;
 var o='';
 for(var az=0;az<360;az+=5){for(var e=0;e<90;e+=10){var w=slW(d,az+2.5,e+5);if(w<=0)continue;
  var p1=slXY(az,e),p2=slXY(az+5,e),p3=slXY(az+5,e+10),p4=slXY(az,e+10);
  o+='<path d="M'+p1[0].toFixed(1)+' '+p1[1].toFixed(1)+'L'+p2[0].toFixed(1)+' '+p2[1].toFixed(1)+'L'+p3[0].toFixed(1)+' '+p3[1].toFixed(1)+'L'+p4[0].toFixed(1)+' '+p4[1].toFixed(1)+'Z" fill="#2a9d2e" fill-opacity="'+(w*0.45).toFixed(2)+'"/>';}}
 [0,30,60].forEach(function(e){o+='<circle cx="130" cy="130" r="'+(110*(90-e)/90)+'" fill="none" stroke="#bbb"/>';if(e)o+='<text x="132" y="'+(130-110*(90-e)/90+12)+'" fill="#999" font-size="10">'+e+'&deg;</text>';});
 for(var k=0;k<8;k++){var q=slXY(k*45,0),t=slXY(k*45,-12);o+='<line x1="130" y1="130" x2="'+q[0].toFixed(1)+'" y2="'+q[1].toFixed(1)+'" stroke="#ddd"/><text x="'+t[0].toFixed(1)+'" y="'+(t[1]+4).toFixed(1)+'" text-anchor="middle" font-size="12" fill="#555">'+SLD[k]+'</text>';}
 var all=[];if(d.cur)all.push([d.cur,'#d00',1]);var cols=['#1565c0','#6a1b9a','#ef6c00','#00838f','#5d4037','#c2185b','#558b2f','#455a64'];
 d.list.forEach(function(s,i){all.push([s,cols[i%8],0]);});
 all.forEach(function(x){var s=x[0];if(s.path.length>1){var pd='';s.path.forEach(function(p,j){var c=slXY(p[0],p[1]);pd+=(j?'L':'M')+c[0].toFixed(1)+' '+c[1].toFixed(1);});
  o+='<path d="'+pd+'" fill="none" stroke="'+x[1]+'" stroke-width="'+(x[2]?2.5:1.5)+'" stroke-dasharray="'+(x[2]?'':'4 3')+'"/>';var e2=s.path[s.path.length-1],c2=slXY(e2[0],e2[1]);o+='<circle cx="'+c2[0].toFixed(1)+'" cy="'+c2[1].toFixed(1)+'" r="2" fill="'+x[1]+'"/>';}
  if(s.pos&&s.el>0){var c=slXY(s.az,s.el);o+='<circle cx="'+c[0].toFixed(1)+'" cy="'+c[1].toFixed(1)+'" r="'+(x[2]?6:4.5)+'" fill="'+x[1]+'" stroke="#fff"/><text x="'+(c[0]+7).toFixed(1)+'" y="'+(c[1]-6).toFixed(1)+'" font-size="11" fill="'+x[1]+'">'+slEsc(s.sat)+'</text>';}});
 el.innerHTML=o;
 var h='<div style="overflow-x:auto"><table class="pft slt"><tr><th></th><th>Satellite</th><th>Az</th><th>El</th><th>Sky</th><th>Open<br>min</th><th>Score</th><th>State</th></tr>';
 all.forEach(function(x){var s=x[0],st;
  var bs='width:auto;line-height:1.5rem;font-size:0.8rem;padding:0 8px;margin:2px 0;';
  if(x[2])st='<b>listening</b>'+(s.man?' (picked by hand, until the pass is over)<br><button style="'+bs+'" onclick="return slAuto()">Auto</button>':'');else if(s.next==2)st='<span class="G">taken up within 15 s</span>';else if(s.left<=0)st='nothing left'+(s.path.length?'':(s.pos&&s.el<=0?' (below horizon)':''));else if(s.next==1)st='first in line';else st='waiting';
  if(!x[2])st+='<br><span style="color:#888">'+Math.round(s.age/60)+' min ago</span>'+(s.path.length?'<br><button style="'+bs+'" data-i="'+s.id+'" data-s="'+slEsc(s.sat).replace(/"/g,'&quot;')+'" onclick="return slTake(this)">Listen</button>':'');
  h+='<tr><td><span style="color:'+x[1]+'">&#9679;</span></td><td title="'+slEsc(s.mode)+' '+s.freq.toFixed(3)+' MHz">'+slEsc(s.sat)+'</td><td>'+(s.pos?s.az+'&deg; '+slDir(s.az):'-')+'</td><td>'+(s.pos?s.el.toFixed(0)+'&deg;':'-')+'</td><td>'+(s.pos&&s.el>0?s.w+'%':'-')+'</td><td>'+s.left+'</td><td>'+s.score.toFixed(1)+'</td><td>'+st+'</td></tr>';});
 h+='</table></div>';
 if(!d.cur&&!d.list.length)h='<div style="color:#666">No satellite assigned yet.</div>';
 document.getElementById('sltab').innerHTML=h+(d.on?'':'<div class="R">Smart satellite selection is off (Station options): the station takes every assignment.</div>');}
function slReq(q){var x=new XMLHttpRequest();x.onreadystatechange=function(){if(x.readyState==4&&x.status==200){try{sl.d=JSON.parse(x.responseText);slDraw();}catch(e){}}};x.open('GET','sel'+(q||''),true);x.send();}
function slTake(b){b.disabled=true;b.textContent='...';slReq('?take='+b.getAttribute('data-i')+'&sat='+encodeURIComponent(b.getAttribute('data-s')));setTimeout(slReq,2000);return false;}
function slAuto(){slReq('?auto=1');setTimeout(slReq,2000);return false;}
function slLoad(){if(!document.hidden)slReq();setTimeout(slLoad,10000);}
window.addEventListener('load',slLoad);)~~";
const char SEL_BLOCK[] PROGMEM = R"~~(<style>.slt{font-size:0.8em;}.slt td,.slt th{padding:2px 3px;}.slt td:last-child,.slt td:nth-child(2){white-space:normal;}.slt td:last-child{min-width:5em;}.slt td:nth-child(2){overflow-wrap:anywhere;min-width:4em;}</style><div style="max-width:640px;margin:10px auto;border:3px groove;border-radius:0.3rem;padding:10px;font-family:Arial;"><h3>Satellite selection</h3><svg id="slsvg" viewBox="0 0 260 260" style="width:100%;max-width:360px;height:auto;font-family:Arial;"></svg><div id="sltab"></div><div style="font-size:0.8em;color:#666;text-align:left;margin-top:8px;">Sky seen from the station: center overhead, edge the horizon, north up. Green: sky weight from Station options (darker = more open). Dots: where each satellite is now; lines: the rest of its pass (next 15 min, the end marked with a small dot). Red: the satellite listened to; dashed: assignments turned down and kept for 20 min. Open min: minutes left with a sky weight of 50 % or more; score: those minutes weighted by elevation and sky weight. A kept assignment is taken up again when the current pass has nothing left, or when the part of its pass that waiting until the current pass ends would lose scores 1.5 times what is left of the current one (1.2 times when the current one has 2 open minutes or less left): a satellite that is just rising does not take the place of one high in the sky, it is taken up after it. Listen: take that satellite now whatever its score and keep it until its pass is over (other assignments are turned down meanwhile, at most 30 min); Auto: back to the smart selection. Updated every 10 s.</div></div>)~~";
const char IOTWEBCONF_WORLDMAP_SCRIPT[] PROGMEM  ="var wmx=null,wmt;function wmf(p){var sp,mc,gs,lp;clearTimeout(wmt);if(document.hidden){wmt=setTimeout(wmf,5000);return false;}wmx=new XMLHttpRequest();wmx.onreadystatechange=function() {if(wmx.readyState==4&&wmx.status==200){var wma=wmx.responseText;var wmp = wma.split(',');sp=document.getElementById('wmsatpos');sp.setAttribute('cx', wmp[0]);sp.setAttribute('cy', wmp[1]);mc=document.getElementById('modemconfig');for(let r=0;r<6;r++){mc.rows[r].cells[1].innerHTML=wmp[r+2]};if(wmp[2]=='LoRa'){mc.rows[3].cells[0].innerHTML='Spreading Factor ';mc.rows[4].cells[0].innerHTML='Coding Rate ';}else{mc.rows[3].cells[0].innerHTML='Bitrate ';mc.rows[4].cells[0].innerHTML='Frequency dev ';};gs=document.getElementById('gsstatus');for(let r=0;r<6;r++){gs.rows[r].cells[1].innerHTML=wmp[r+8];};sd=document.getElementById('satdata');for(let r=0;r<6;r++){sd.rows[r].cells[1].innerHTML=wmp[r+14];};lp=document.getElementById('lastpacket');for(let r=0;r<4;r++){lp.rows[r].cells[1].innerHTML=wmp[r+20];};lp.rows[4].cells[0].innerHTML=wmp[24];var pb=document.getElementById('pwbat');if(pb&&wmp[25]!==undefined)pb.innerHTML=wmp[25];var pt=document.getElementById('pwtemp');if(pt&&wmp[26]!==undefined)pt.innerHTML=wmp[26];var pbt=document.getElementById('pwboot');if(pbt&&wmp[27]!==undefined)pbt.innerHTML=wmp[27];var ph=document.getElementById('pwheap');if(ph&&wmp[28]!==undefined)ph.innerHTML=wmp[28];var pm=document.getElementById('pwmqtt');if(pm&&wmp[29]!==undefined)pm.innerHTML=wmp[29];}};wmx.open('GET','wm',true);wmx.send();wmt=setTimeout(wmf,5000);return false;}window.addEventListener('load', wmf);";
const char IOTWEBCONF_CONFIG_STYLE_INNER[] PROGMEM = " fieldset[id='Board config'] div:nth-of-type(3) ~ div { display:none}";