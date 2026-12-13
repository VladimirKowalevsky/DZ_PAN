//  ДЗ по ПАНУ. Оптимальная программная траектория ЛА (Ту-134) в области V-H методом динамического программирования.
//  Вариант: Ту-134, 90 % тяги, V: 320 -> 720 км/ч, H: 400 -> 6500 м
//  Критерий: минимум времени полёта ИЛИ минимум расхода топлива.
#include <iostream>
#include <fstream>
#include <vector>
#include <cmath>
#include <iomanip>
#include <string>
#include <limits>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
 
using std::vector;
typedef vector<vector<double>> Mat;
 
//  исходные данные 
const double g       = 9.81;      // ускорение свободного падения, м/с^2
const double MASS    = 47000.0;   // масса ЛА, кг (считаем постоянной на манёвре)
const double S_WING  = 127.0;     // площадь крыла, м^2
const int    N_ENG   = 2;         // число двигателей (2 x Д-30)
const double K_THR   = 0.90;      // максимальная доля используемой тяги (вариант: 90 %)
const double PHI_P   = 1.0;       // угол установки двигателя, град
const double THR_ALT = 0.8;       // показатель падения тяги с высотой P ~ (ro/ro4000)^0.8
const double INF     = 1e9;       // "запрещённый" переход (режим невозможен)
 
const double Vn = 320.0 / 3.6, Vk = 720.0 / 3.6;   // начальная / конечная скорость, м/с
const double Hn = 400.0,       Hk = 6500.0;        // начальная / конечная высота, м
 
// ------------------- аппроксимации (МНК, раздел 4 отчёта) -------------------
// плотность воздуха, кг/м^3 (ГОСТ 4401-81, H в метрах, полином 3-й степени)
double ro(double H) {
    double h = H / 1000.0;
    return 1.225037928 - 0.1176552591 * h + 0.00432684792 * h * h - 6.75767145e-05 * h * h * h;
}
// скорость звука, м/с (полином 2-й степени)
double a_snd(double H) {
    double h = H / 1000.0;
    return 340.2878046 - 3.826104093 * h - 0.02463843833 * h * h;
}
// коэффициент подъёмной силы Cy(alpha), alpha в градусах (полином 3-й степени, для графика)
double Cy(double al) {
    return -0.2234285714285730 + 0.1278571428571437 * al - 0.0035714285714287 * al * al
           + 7.7098821e-18 * al * al * al;
}
// линейная аппроксимация Cy = cy0 + cy1*alpha (нужна для вывода угла атаки)
const double cy0 = -0.102, cy1 = 0.085;    // cy1 - на градус
// коэффициент лобового сопротивления Cx(alpha), alpha в градусах
const double AL_MIN = 4.0, AL_MAX = 8.0;   // диапазон, в котором заданы графики Cy, Cx
double Cx(double al) {
    if (al < AL_MIN) al = AL_MIN;          // за пределами таблицы полином не экстраполируем
    if (al > AL_MAX) al = AL_MAX;
    return 0.2550000000000247 - 0.1408333333333484 * al + 0.0275000000000030 * al * al
           - 0.0016666666666669 * al * al * al;
}
// тяга двигателей на H = 4000 м от числа Маха (по рис. 9), Н
double P4000(double M) {
    return 44294.8064442557 + 47830.2664371879 * M - 126839.0779774459 * M * M
           + 95497.6562483121 * M * M * M;
}
// полная тяга силовой установки P(V,H), Н: 2 двигателя, 90 %, поправка на высоту
double Thrust(double V, double H) {
    double M = V / a_snd(H);
    return N_ENG * K_THR * P4000(M) * std::pow(ro(H) / ro(4000.0), THR_ALT);
}
// удельный расход топлива Cp, кг/(кгс*ч) (снят с рис. 10, 12 линейной аппроксимацией)
double Cp(double V, double H) {
    double M = V / a_snd(H);
    return 0.72 + 0.45 * (M - 0.3);
}
 
// -------------------- результат расчёта одного элементарного участка --------
struct Seg {
    double t;      // время, с
    double m;      // расход топлива, кг
    double L;      // пройденная дальность, м
    double alpha;  // угол атаки, град
    double theta;  // угол наклона траектории, град
};
 
// угол атаки из условия Y + P*sin(alpha+phi) = m*g (формула (11) отчёта)
double Alpha(double V, double H, double P) {
    double qS = ro(H) * V * V / 2.0 * S_WING;
    return (MASS * g - P * PHI_P / 57.3 - cy0 * qS) / (P / 57.3 + cy1 * qS);
}
double DragX(double V, double H, double al) { return Cx(al) * ro(H) * V * V / 2.0 * S_WING; }
double fuel(double P, double V, double H, double t) { return P / g * Cp(V, H) * t / 3600.0; }
 
// 1) РАЗГОН: H = const, V1 -> V2, theta = 0
Seg Razgon(double H, double V1, double V2) {
    double V = 0.5 * (V1 + V2);
    double P = Thrust(V, H);
    double al = Alpha(V, H, P);
    double X = DragX(V, H, al);
    double F = P * std::cos((al + PHI_P) / 57.3) - X;           // избыток продольной силы
    Seg s = {INF, INF, 0, al, 0};
    if (F <= 0) return s;                                       // разгон невозможен
    s.t = MASS * (V2 - V1) / F;
    s.m = fuel(P, V, H, s.t);
    s.L = V * s.t;
    return s;
}
// 2) ПОДЪЁМ: V = const, H1 -> H2
Seg Podyom(double H1, double H2, double V) {
    double H = 0.5 * (H1 + H2);
    double P = Thrust(V, H);
    double al = Alpha(V, H, P);
    double X = DragX(V, H, al);
    double th = (P - X) * 57.3 / (MASS * g);                    // угол наклона, град (17)
    Seg s = {INF, INF, 0, al, th};
    if (th <= 0) return s;                                      // набор высоты невозможен
    s.t = 57.3 * (H2 - H1) / (V * th);                          // (16)
    s.m = fuel(P, V, H, s.t);
    s.L = V * s.t * std::cos(th / 57.3);
    return s;
}
// 3) РАЗГОН-ПОДЪЁМ: одновременное изменение V и H, dV/dH = k = const
Seg RazgPod(double H1, double H2, double V1, double V2) {
    double H = 0.5 * (H1 + H2), V = 0.5 * (V1 + V2);
    double P = Thrust(V, H);
    double al = Alpha(V, H, P);
    double X = DragX(V, H, al);
    double k = (V2 - V1) / (H2 - H1);
    double sth = (P * std::cos((al + PHI_P) / 57.3) - X) / (MASS * (k * V + g));   // (28)
    Seg s = {INF, INF, 0, al, 0};
    if (sth <= 0) return s;
    s.theta = std::asin(sth) * 57.3;
    s.t = std::log(V2 / V1) / (k * sth);                        // (26)
    s.m = fuel(P, V, H, s.t);
    s.L = (H2 - H1) * std::sqrt(1.0 - sth * sth) / sth;         // int V*cos(theta) dt
    return s;
}
 
// --------------------------- вывод матриц -----------------------------------
void printMat(std::ostream& o, const std::string& title, const Mat& A, int rows, int cols,
              const vector<std::string>& rowLab, const vector<std::string>& colLab, int prec) {
    o << "\n" << title << "\n" << std::setw(12) << "H\\V";
    for (int c = 0; c < cols; ++c) o << std::setw(12) << colLab[c];
    o << "\n";
    for (int r = rows - 1; r >= 0; --r) {          // сверху - большие высоты
        o << std::setw(12) << rowLab[r];
        for (int c = 0; c < cols; ++c) {
            if (A[c][r] >= INF / 2) o << std::setw(12) << "inf";
            else o << std::setw(12) << std::fixed << std::setprecision(prec) << A[c][r];
        }
        o << "\n";
    }
}
 
struct Result { vector<int> pi, pj; double T, M, L; };
 
// --------------------- динамическое программирование ------------------------
// Cr, Cp_, Cpr - матрицы затрат (время или топливо) для трёх типов переходов.
// Узел (i,j): i - номер узла по скорости, j - по высоте. Идём от конца к началу.
Result solveDP(int n, const Mat& Cr, const Mat& Cpd, const Mat& Cpr, Mat& Smat,
               vector<vector<char>>& dir) {
    Smat.assign(n + 1, vector<double>(n + 1, INF));
    dir.assign(n + 1, vector<char>(n + 1, '.'));
    Smat[n][n] = 0.0;                                           // конечная точка
    for (int i = n; i >= 0; --i)
        for (int j = n; j >= 0; --j) {
            if (i == n && j == n) continue;
            double best = INF; char d = '.';
            if (i < n && Cr[i][j] < INF / 2 && Smat[i + 1][j] < INF / 2 &&
                Cr[i][j] + Smat[i + 1][j] < best) { best = Cr[i][j] + Smat[i + 1][j]; d = 'V'; }
            if (j < n && Cpd[i][j] < INF / 2 && Smat[i][j + 1] < INF / 2 &&
                Cpd[i][j] + Smat[i][j + 1] < best) { best = Cpd[i][j] + Smat[i][j + 1]; d = 'H'; }
            if (i < n && j < n && Cpr[i][j] < INF / 2 && Smat[i + 1][j + 1] < INF / 2 &&
                Cpr[i][j] + Smat[i + 1][j + 1] < best) { best = Cpr[i][j] + Smat[i + 1][j + 1]; d = 'D'; }
            Smat[i][j] = best; dir[i][j] = d;
        }
    Result R; R.T = R.M = R.L = 0;
    int i = 0, j = 0; R.pi.push_back(i); R.pj.push_back(j);
    while (!(i == n && j == n) && dir[i][j] != '.') {            // восстановление пути
        char d = dir[i][j];
        if (d == 'V') ++i; else if (d == 'H') ++j; else { ++i; ++j; }
        R.pi.push_back(i); R.pj.push_back(j);
    }
    return R;
}
 
int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif
    int n;
    std::cout << "Введите количество элементарных разбиений n: ";
    std::cin >> n;
    double dH = (Hk - Hn) / n, dV = (Vk - Vn) / n;
    auto Hn_ = [&](int j) { return Hn + j * dH; };
    auto Vn_ = [&](int i) { return Vn + i * dV; };
 
    // матрицы участков: индексы [i][j], i - узел/интервал по V, j - узел/интервал по H
    vector<vector<Seg>> Sr(n, vector<Seg>(n + 1)),      // разгон: интервал V_i..V_i+1 на высоте H_j
                        Sp(n + 1, vector<Seg>(n)),      // подъём: интервал H_j..H_j+1 при V_i
                        Sd(n, vector<Seg>(n));          // разгон-подъём: клетка (i,j)
    for (int i = 0; i < n; ++i)
        for (int j = 0; j <= n; ++j) Sr[i][j] = Razgon(Hn_(j), Vn_(i), Vn_(i + 1));
    for (int i = 0; i <= n; ++i)
        for (int j = 0; j < n; ++j) Sp[i][j] = Podyom(Hn_(j), Hn_(j + 1), Vn_(i));
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) Sd[i][j] = RazgPod(Hn_(j), Hn_(j + 1), Vn_(i), Vn_(i + 1));
 
    // выделяем отдельные матрицы времени и топлива
    Mat TR(n, vector<double>(n + 1)), TP(n + 1, vector<double>(n)), TD(n, vector<double>(n));
    Mat MR = TR, MP = TP, MD = TD;
    for (int i = 0; i < n; ++i) for (int j = 0; j <= n; ++j) { TR[i][j] = Sr[i][j].t; MR[i][j] = Sr[i][j].m; }
    for (int i = 0; i <= n; ++i) for (int j = 0; j < n; ++j) { TP[i][j] = Sp[i][j].t; MP[i][j] = Sp[i][j].m; }
    for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) { TD[i][j] = Sd[i][j].t; MD[i][j] = Sd[i][j].m; }
 
    // подписи
    vector<std::string> vLabInt, vLabNode, hLabInt, hLabNode;
    auto fmt = [](double x) { std::ostringstream s; s << std::fixed << std::setprecision(0) << x; return s.str(); };
    for (int i = 0; i < n; ++i) vLabInt.push_back(fmt(Vn_(i) * 3.6) + "-" + fmt(Vn_(i + 1) * 3.6));
    for (int i = 0; i <= n; ++i) vLabNode.push_back(fmt(Vn_(i) * 3.6));
    for (int j = 0; j < n; ++j) hLabInt.push_back(fmt(Hn_(j)) + "-" + fmt(Hn_(j + 1)));
    for (int j = 0; j <= n; ++j) hLabNode.push_back(fmt(Hn_(j)));
 
    std::ostream& o = std::cout;
    o << "\nШаги: dH = " << dH << " м, dV = " << dV * 3.6 << " км/ч";
    printMat(o, "Матрица разгона, время [с]  (строки - высота узла, столбцы - интервал скорости [км/ч])",
             TR, n + 1, n, hLabNode, vLabInt, 2);
    printMat(o, "Матрица подъёма, время [с]  (строки - интервал высоты, столбцы - скорость узла [км/ч])",
             TP, n, n + 1, hLabInt, vLabNode, 2);
    printMat(o, "Матрица разгона-подъёма, время [с]", TD, n, n, hLabInt, vLabInt, 2);
    printMat(o, "Матрица разгона, расход топлива [кг]", MR, n + 1, n, hLabNode, vLabInt, 1);
    printMat(o, "Матрица подъёма, расход топлива [кг]", MP, n, n + 1, hLabInt, vLabNode, 1);
    printMat(o, "Матрица разгона-подъёма, расход топлива [кг]", MD, n, n, hLabInt, vLabInt, 1);
 
    // ---- два критерия оптимизации ----
    const char* crName[2] = {"минимум времени", "минимум расхода топлива"};
    Mat Sm[2]; vector<vector<char>> dir[2]; Result R[2];
    for (int c = 0; c < 2; ++c) {
        R[c] = solveDP(n, c == 0 ? TR : MR, c == 0 ? TP : MP, c == 0 ? TD : MD, Sm[c], dir[c]);
        // суммируем время, топливо и дальность вдоль найденного пути
        std::ofstream f(c == 0 ? "path_time.csv" : "path_fuel.csv");
        f << std::fixed << std::setprecision(4);
        f << "step;type;V_start_kmh;H_start_m;V_end_kmh;H_end_m;alpha_deg;theta_deg;dt_s;dm_kg;dL_km;t_s;m_kg;L_km\n";
        double t = 0, m = 0, L = 0;
        f << 0 << ";start;" << Vn * 3.6 << ";" << Hn << ";" << Vn * 3.6 << ";" << Hn << ";;;;;;0;0;0\n";
        for (size_t s = 0; s + 1 < R[c].pi.size(); ++s) {
            int i = R[c].pi[s], j = R[c].pj[s], i2 = R[c].pi[s + 1], j2 = R[c].pj[s + 1];
            Seg q; std::string type;
            if (j2 == j) { q = Sr[i][j]; type = "razgon"; }
            else if (i2 == i) { q = Sp[i][j]; type = "podyom"; }
            else { q = Sd[i][j]; type = "razg-podyom"; }
            t += q.t; m += q.m; L += q.L;
            f << s + 1 << ";" << type << ";" << Vn_(i) * 3.6 << ";" << Hn_(j) << ";" << Vn_(i2) * 3.6 << ";"
              << Hn_(j2) << ";" << q.alpha << ";" << q.theta << ";" << q.t << ";" << q.m << ";" << q.L / 1000
              << ";" << t << ";" << m << ";" << L / 1000 << "\n";
        }
        R[c].T = t; R[c].M = m; R[c].L = L;
        // матрица суммарных затрат и отметка пути
        o << "\nИтоговая матрица (" << crName[c] << "), "
          << (c == 0 ? "с" : "кг") << " (строки - высота, столбцы - скорость узла)\n";
        o << std::setw(8) << "H\\V";
        for (int i = 0; i <= n; ++i) o << std::setw(9) << vLabNode[i];
        o << "\n";
        for (int j = n; j >= 0; --j) {
            o << std::setw(8) << hLabNode[j];
            for (int i = 0; i <= n; ++i) {
                bool onPath = false;
                for (size_t s = 0; s < R[c].pi.size(); ++s) if (R[c].pi[s] == i && R[c].pj[s] == j) onPath = true;
                std::ostringstream cell;
                if (Sm[c][i][j] >= INF / 2) cell << "inf"; else cell << std::fixed << std::setprecision(1) << Sm[c][i][j];
                cell << (onPath ? "*" : "");
                o << std::setw(9) << cell.str();
            }
            o << "\n";
        }
    }
    o << "\n================ ИТОГ (n = " << n << ") ================\n" << std::fixed << std::setprecision(2);
    for (int c = 0; c < 2; ++c)
        o << "Критерий: " << crName[c] << ": время = " << R[c].T << " с (" << R[c].T / 60
          << " мин), топливо = " << R[c].M << " кг, дальность = " << R[c].L / 1000 << " км\n";
    return 0;
}
