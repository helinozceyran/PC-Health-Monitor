#define _WIN32_WINNT 0x0601
#define COBJMACROS

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <iphlpapi.h>
#include <pdh.h>
#include <wbemidl.h>
#include <oleauto.h>
#include <time.h>


double cpu = -1;
double ram = -1;
double disk = -1;
double swap = -1;

double download = -1;
double upload = -1;

volatile LONG sicaklik = -1;

int alarmAktif = 0;

PDH_HQUERY sorgu = NULL;
PDH_HCOUNTER sayac = NULL;


COLORREF renkBelirle(double oran)
{
    if (oran < 0)
        return RGB(100, 110, 125);

    else if (oran < 50)
        return RGB(34, 197, 94);

    else if (oran < 70)
        return RGB(59, 130, 246);

    else if (oran < 80)
        return RGB(234, 179, 8);

    else if (oran <= 90)
        return RGB(249, 115, 22);

    else
        return RGB(239, 68, 68);
}


COLORREF sicaklikRengi(double derece)
{
    if (derece < 0)
        return RGB(100, 110, 125);

    else if (derece < 60)
        return RGB(34, 197, 94);

    else if (derece < 70)
        return RGB(59, 130, 246);

    else if (derece < 80)
        return RGB(234, 179, 8);

    else if (derece < 90)
        return RGB(249, 115, 22);

    else
        return RGB(239, 68, 68);
}

ULONGLONG zamanDonustur(FILETIME zaman)
{
    ULARGE_INTEGER sonuc;

    sonuc.LowPart = zaman.dwLowDateTime;
    sonuc.HighPart = zaman.dwHighDateTime;

    return sonuc.QuadPart;
}

double cpuOlc(void)
{
    static ULONGLONG eskiBos = 0;
    static ULONGLONG eskiKernel = 0;
    static ULONGLONG eskiUser = 0;
    static int ilkOlcum = 1;

    FILETIME bos, kernel, user;

    if (!GetSystemTimes(&bos, &kernel, &user))
        return -1;

    ULONGLONG yeniBos = zamanDonustur(bos);
    ULONGLONG yeniKernel = zamanDonustur(kernel);
    ULONGLONG yeniUser = zamanDonustur(user);

    ULONGLONG bosFark = yeniBos - eskiBos;

    ULONGLONG toplamFark =
        (yeniKernel - eskiKernel) +
        (yeniUser - eskiUser);

    eskiBos = yeniBos;
    eskiKernel = yeniKernel;
    eskiUser = yeniUser;

    if (ilkOlcum)
    {
        ilkOlcum = 0;
        return -1;
    }

    if (toplamFark == 0 || bosFark > toplamFark)
        return -1;

    return 100.0 *
        (toplamFark - bosFark) / toplamFark;
}


double ramOlc(void)
{
    MEMORYSTATUSEX bilgi;

    bilgi.dwLength = sizeof(bilgi);

    if (GlobalMemoryStatusEx(&bilgi))
        return bilgi.dwMemoryLoad;

    return -1;
}

double diskOlc(void)
{
    ULARGE_INTEGER toplamDisk;
    ULARGE_INTEGER bosDisk;

    if (GetDiskFreeSpaceExA(
        "C:\\",
        NULL,
        &toplamDisk,
        &bosDisk))
    {
        if (toplamDisk.QuadPart == 0)
            return -1;

        return 100.0 *
            (toplamDisk.QuadPart - bosDisk.QuadPart)
            / toplamDisk.QuadPart;
    }

    return -1;
}


void swapBaslat(void)
{
    if (PdhOpenQueryA(NULL, 0, &sorgu) != ERROR_SUCCESS)
        return;

    if (PdhAddEnglishCounterA(
        sorgu,
        "\\Paging File(_Total)\\% Usage",
        0,
        &sayac) != ERROR_SUCCESS)
    {
        PdhCloseQuery(sorgu);
        sorgu = NULL;
        sayac = NULL;
    }
}

double swapOlc(void)
{
    PDH_FMT_COUNTERVALUE deger;

    if (sorgu == NULL)
        return -1;

    if (PdhCollectQueryData(sorgu) != ERROR_SUCCESS)
        return -1;

    if (PdhGetFormattedCounterValue(
        sayac,
        PDH_FMT_DOUBLE,
        NULL,
        &deger) == ERROR_SUCCESS)
    {
        if (deger.CStatus == 0 || deger.CStatus == 1)
            return deger.doubleValue;
    }

    return -1;
}


void internetOlc(void)
{
    static ULONGLONG eskiIndirme = 0;
    static ULONGLONG eskiYukleme = 0;
    static ULONGLONG eskiZaman = 0;

    PMIB_IF_TABLE2 tablo = NULL;

    ULONGLONG yeniIndirme = 0;
    ULONGLONG yeniYukleme = 0;
    ULONGLONG yeniZaman = GetTickCount64();

    if (GetIfTable2(&tablo) != NO_ERROR)
    {
        download = -1;
        upload = -1;
        eskiZaman = 0;
        return;
    }

    for (ULONG i = 0; i < tablo->NumEntries; i++)
    {
        MIB_IF_ROW2 *satir = &tablo->Table[i];

        if (satir->InterfaceAndOperStatusFlags.HardwareInterface)
        {
            yeniIndirme += satir->InOctets;
            yeniYukleme += satir->OutOctets;
        }
    }

    FreeMibTable(tablo);

    if (eskiZaman != 0 &&
        yeniZaman > eskiZaman &&
        yeniIndirme >= eskiIndirme &&
        yeniYukleme >= eskiYukleme)
    {
        double sure =
            (yeniZaman - eskiZaman) / 1000.0;

        download =
            (yeniIndirme - eskiIndirme)
            / sure / 1000000.0;

        upload =
            (yeniYukleme - eskiYukleme)
            / sure / 1000000.0;
    }
    else
    {
        download = -1;
        upload = -1;
    }

    eskiIndirme = yeniIndirme;
    eskiYukleme = yeniYukleme;
    eskiZaman = yeniZaman;
}


DWORD WINAPI sicaklikOlc(LPVOID parametre)
{
    IWbemLocator *locator = NULL;

    HRESULT sonuc = CoInitializeEx(
        NULL, COINIT_MULTITHREADED);

    if (FAILED(sonuc))
        return 0;

    CoInitializeSecurity(
        NULL, -1, NULL, NULL,
        RPC_C_AUTHN_LEVEL_DEFAULT,
        RPC_C_IMP_LEVEL_IMPERSONATE,
        NULL, EOAC_NONE, NULL);

    sonuc = CoCreateInstance(
        &CLSID_WbemLocator,
        NULL,
        CLSCTX_INPROC_SERVER,
        &IID_IWbemLocator,
        (void **)&locator);

    if (FAILED(sonuc))
    {
        CoUninitialize();
        return 0;
    }

    while (1)
    {
        IWbemServices *servis = NULL;
        IEnumWbemClassObject *liste = NULL;

        LONG olcum = -1;

        BSTR alan = SysAllocString(
            L"ROOT\\LibreHardwareMonitor");

        sonuc = IWbemLocator_ConnectServer(
            locator, alan, NULL, NULL,
            NULL, 0, NULL, NULL, &servis);

        SysFreeString(alan);

        if (SUCCEEDED(sonuc))
        {
            CoSetProxyBlanket(
                (IUnknown *)servis,
                RPC_C_AUTHN_WINNT,
                RPC_C_AUTHZ_NONE,
                NULL,
                RPC_C_AUTHN_LEVEL_CALL,
                RPC_C_IMP_LEVEL_IMPERSONATE,
                NULL,
                EOAC_NONE);

            BSTR dil = SysAllocString(L"WQL");

            BSTR komut = SysAllocString(
                L"SELECT Value FROM Sensor "
                L"WHERE SensorType='Temperature' "
                L"AND (Name='CPU Package' "
                L"OR Name='Core (Tctl/Tdie)' "
                L"OR Name='Core (Tdie)')");

            sonuc = IWbemServices_ExecQuery(
                servis,
                dil,
                komut,
                WBEM_FLAG_FORWARD_ONLY |
                WBEM_FLAG_RETURN_IMMEDIATELY,
                NULL,
                &liste);

            SysFreeString(dil);
            SysFreeString(komut);

            if (SUCCEEDED(sonuc))
            {
                IWbemClassObject *nesne = NULL;
                ULONG adet = 0;

                while (IEnumWbemClassObject_Next(
                    liste, 2000, 1,
                    &nesne, &adet) == S_OK
                    && adet > 0)
                {
                    VARIANT deger;
                    VariantInit(&deger);

                    if (SUCCEEDED(
                        IWbemClassObject_Get(
                            nesne, L"Value",
                            0, &deger,
                            NULL, NULL)))
                    {
                        VARIANT sayi;
                        VariantInit(&sayi);

                        if (SUCCEEDED(
                            VariantChangeType(
                                &sayi,
                                &deger,
                                0,
                                VT_R8)))
                        {
                            double derece = sayi.dblVal;

                            if (derece >= 0 &&
                                derece <= 150 &&
                                derece * 10 > olcum)
                            {
                                olcum =
                                    (LONG)(derece * 10);
                            }
                        }

                        VariantClear(&sayi);
                    }

                    VariantClear(&deger);
                    IWbemClassObject_Release(nesne);
                }

                IEnumWbemClassObject_Release(liste);
            }

            IWbemServices_Release(servis);
        }

        InterlockedExchange(&sicaklik, olcum);

        Sleep(5000);
    }

    return 0;
}
void logKaydet(const char *donanim, double oran)
{
    FILE *dosya;

    dosya = fopen("sistem_log.txt", "a");

    if (dosya == NULL)
        return;

    time_t zaman = time(NULL);
    struct tm *tarih = localtime(&zaman);

    if (tarih == NULL)
    {
        fclose(dosya);
        return;
    }

    char tarihMetni[50];

    strftime(tarihMetni, sizeof(tarihMetni),
             "%d.%m.%Y %H:%M:%S", tarih);

    fprintf(dosya, "%s - %s - Kritik deger: %.2f\n",
            tarihMetni, donanim, oran);

    fclose(dosya);
}
void verileriGuncelle(void)
{
    cpu = cpuOlc();
    ram = ramOlc();
    disk = diskOlc();
    swap = swapOlc();

    internetOlc();

    double derece =
        InterlockedCompareExchange(
            &sicaklik, 0, 0) / 10.0;

    if (cpu > 90 ||
        ram > 90 ||
        disk > 90 ||
        derece >= 90)
    {
        if (!alarmAktif)
{
    MessageBeep(MB_ICONWARNING);

    if (cpu > 90)
        logKaydet("CPU", cpu);

    if (ram > 90)
        logKaydet("RAM", ram);

    if (disk > 90)
        logKaydet("DISK", disk);

    if (derece >= 90)
        logKaydet("CPU SICAKLIGI", derece);

    alarmAktif = 1;
}
    }
    else
    {
        alarmAktif = 0;
    }
}


void yaziYaz(
    HDC hdc,
    int x,
    int y,
    int genislik,
    int yukseklik,
    const char *metin,
    int boyut,
    COLORREF renk)
{
    HFONT font = CreateFontA(
        boyut, 0, 0, 0,
        FW_BOLD,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY,
        DEFAULT_PITCH,
        "Segoe UI");

    HFONT eskiFont =
        (HFONT)SelectObject(hdc, font);

    RECT alan = {
        x, y,
        x + genislik,
        y + yukseklik
    };

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, renk);

    DrawTextA(
        hdc, metin, -1, &alan,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, eskiFont);
    DeleteObject(font);
}

void gostergeCiz(
    HDC hdc,
    int x,
    int y,
    int yaricap,
    double deger,
    const char *baslik,
    int sicaklikMi)
{
    COLORREF renk;

    if (sicaklikMi)
        renk = sicaklikRengi(deger);
    else
        renk = renkBelirle(deger);

    HPEN arkaKalem =
        CreatePen(
            PS_SOLID, 15,
            RGB(51, 65, 85));

    HPEN renkKalem =
        CreatePen(PS_SOLID, 15, renk);

    HPEN eskiKalem =
        (HPEN)SelectObject(hdc, arkaKalem);

    HBRUSH eskiFirca =
        (HBRUSH)SelectObject(
            hdc, GetStockObject(NULL_BRUSH));


    Ellipse(
        hdc,
        x - yaricap,
        y - yaricap,
        x + yaricap,
        y + yaricap);


    SelectObject(hdc, renkKalem);

    double oran = deger;

    if (oran > 100)
        oran = 100;

    if (oran >= 100)
    {
        Ellipse(
            hdc,
            x - yaricap,
            y - yaricap,
            x + yaricap,
            y + yaricap);
    }
    else if (oran > 0)
    {
        MoveToEx(
            hdc, x, y - yaricap, NULL);

        AngleArc(
            hdc,
            x, y,
            yaricap,
            90.0f,
            (FLOAT)(-360.0 * oran / 100.0));
    }

    SelectObject(hdc, eskiKalem);
    SelectObject(hdc, eskiFirca);

    DeleteObject(arkaKalem);
    DeleteObject(renkKalem);

    char metin[64];

    if (deger < 0)
        sprintf(metin, "N/A");
    else if (sicaklikMi)
        sprintf(metin, "%.1f C", deger);
    else
        sprintf(metin, "%%%.0f", deger);

    yaziYaz(
        hdc,
        x - yaricap,
        y - 25,
        yaricap * 2,
        50,
        metin,
        28,
        renk);


    yaziYaz(
        hdc,
        x - yaricap - 25,
        y + yaricap + 15,
        yaricap * 2 + 50,
        30,
        baslik,
        19,
        RGB(230, 235, 245));
}


void arayuzCiz(HDC hdc, RECT alan)
{
    HBRUSH arkaPlan =
        CreateSolidBrush(RGB(15, 23, 42));

    FillRect(hdc, &alan, arkaPlan);
    DeleteObject(arkaPlan);

    int genislik = alan.right;

    double derece =
        InterlockedCompareExchange(
            &sicaklik, 0, 0) / 10.0;

    yaziYaz(
        hdc, 0, 15,
        genislik, 40,
        "PC HEALTH MONITOR",
        30,
        RGB(255, 255, 255));


    gostergeCiz(
        hdc, genislik / 4, 155,
        70, disk, "DISK DOLULUGU", 0);

    gostergeCiz(
        hdc, genislik * 3 / 4, 155,
        70, ram, "RAM KULLANIMI", 0);

    gostergeCiz(
        hdc, genislik / 4, 365,
        70, derece, "CPU SICAKLIGI", 1);

    gostergeCiz(
        hdc, genislik * 3 / 4, 365,
        70, cpu, "CPU KULLANIMI", 0);

    char indirmeMetni[100];
    char yuklemeMetni[100];
    char swapMetni[100];
    char sureMetni[100];

    if (download < 0)
        sprintf(indirmeMetni, "Indirme: N/A");
    else
        sprintf(
            indirmeMetni,
            "Indirme: %.2f MB/s",
            download);

    if (upload < 0)
        sprintf(yuklemeMetni, "Yukleme: N/A");
    else
        sprintf(
            yuklemeMetni,
            "Yukleme: %.2f MB/s",
            upload);

    if (swap < 0)
        sprintf(swapMetni, "Swap: N/A");
    else
        sprintf(swapMetni, "Swap: %%%.1f", swap);


    ULONGLONG saniye = GetTickCount64() / 1000;

    unsigned long long saat = saniye / 3600;
    unsigned long long dakika = (saniye % 3600) / 60;
    unsigned long long sn = saniye % 60;

    sprintf(
        sureMetni,
        "Calisma Suresi: %02llu:%02llu:%02llu",
        saat, dakika, sn);


    yaziYaz(
        hdc, 0, 485,
        genislik / 2, 30,
        indirmeMetni, 18,
        RGB(34, 197, 94));

    yaziYaz(
        hdc, genislik / 2, 485,
        genislik / 2, 30,
        yuklemeMetni, 18,
        RGB(59, 130, 246));

    yaziYaz(
        hdc, 0, 525,
        genislik / 2, 30,
        swapMetni, 18,
        RGB(230, 235, 245));

    yaziYaz(
        hdc, genislik / 2, 525,
        genislik / 2, 30,
        sureMetni, 18,
        RGB(230, 235, 245));

    if (alarmAktif)
    {
        yaziYaz(
            hdc, 0, 580,
            genislik, 35,
            "UYARI: KRITIK SISTEM DEGERI!",
            23,
            RGB(239, 68, 68));
    }
    else
    {
        yaziYaz(
            hdc, 0, 580,
            genislik, 35,
            "Olculen degerler kritik seviyede degil",
            19,
            RGB(34, 197, 94));
    }
}


LRESULT CALLBACK pencereIslemi(
    HWND hwnd,
    UINT mesaj,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (mesaj)
    {
        case WM_CREATE:
        {
            swapBaslat();

            verileriGuncelle();

            HANDLE isParcacigi = CreateThread(
                NULL, 0,
                sicaklikOlc,
                NULL, 0, NULL);

            if (isParcacigi != NULL)
                CloseHandle(isParcacigi);

            SetTimer(hwnd, 1, 1000, NULL);

            return 0;
        }

        case WM_TIMER:
        {
            verileriGuncelle();

            InvalidateRect(hwnd, NULL, FALSE);

            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;

            HDC hdc = BeginPaint(hwnd, &ps);

            RECT alan;
            GetClientRect(hwnd, &alan);


            HDC bellekDC =
                CreateCompatibleDC(hdc);

            HBITMAP bitmap =
                CreateCompatibleBitmap(
                    hdc,
                    alan.right,
                    alan.bottom);

            if (bellekDC && bitmap)
            {
                HBITMAP eskiBitmap =
                    (HBITMAP)SelectObject(
                        bellekDC, bitmap);

                arayuzCiz(bellekDC, alan);

                BitBlt(
                    hdc, 0, 0,
                    alan.right,
                    alan.bottom,
                    bellekDC,
                    0, 0,
                    SRCCOPY);

                SelectObject(
                    bellekDC, eskiBitmap);
            }
            else
            {
                arayuzCiz(hdc, alan);
            }

            if (bitmap)
                DeleteObject(bitmap);

            if (bellekDC)
                DeleteDC(bellekDC);

            EndPaint(hwnd, &ps);

            return 0;
        }

        case WM_DESTROY:

            KillTimer(hwnd, 1);

            if (sorgu != NULL)
                PdhCloseQuery(sorgu);

            PostQuitMessage(0);

            return 0;
    }

    return DefWindowProcA(
        hwnd, mesaj, wParam, lParam);
}


int main(void)
{
    HINSTANCE instance =
        GetModuleHandleA(NULL);

    WNDCLASSA pencere = {0};

    pencere.lpfnWndProc = pencereIslemi;
    pencere.hInstance = instance;
    pencere.lpszClassName = "PCHealthMonitor";
    pencere.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClassA(&pencere))
        return 1;

    DWORD stil =
        WS_OVERLAPPED |
        WS_CAPTION |
        WS_SYSMENU |
        WS_MINIMIZEBOX;

    RECT boyut = {0, 0, 680, 640};

    AdjustWindowRect(&boyut, stil, FALSE);

    HWND hwnd = CreateWindowExA(
        0,
        "PCHealthMonitor",
        "PC Health Monitor v1.0",
        stil,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        boyut.right - boyut.left,
        boyut.bottom - boyut.top,
        NULL,
        NULL,
        instance,
        NULL);

    if (hwnd == NULL)
        return 1;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG mesaj;

    while (GetMessageA(&mesaj, NULL, 0, 0) > 0)
    {
        TranslateMessage(&mesaj);
        DispatchMessageA(&mesaj);
    }

    return 0;
}
