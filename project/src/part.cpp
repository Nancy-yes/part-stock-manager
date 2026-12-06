#include "part.h"

#include <sstream>

using namespace std;

//把通用元器件资料拼成多行字符串
string part::format_details() const {
    ostringstream details;  //规格说明字符串流
    details << "Part ID: " << part_id << '\n'
            << "Name: " << name << '\n'
            << "LCSC Part Name: " << lcsc_part_name << '\n'
            << "Footprint: " << footprint << '\n'
            << "Value: " << value << '\n'
            << "Category: " << category << '\n'
            << "Manufacturer Part: " << manufacturer_part << '\n'
            << "Manufacturer: " << manufacturer << '\n'
            << "Supplier Part: " << supplier_part << '\n'
            << "Stock Quantity: " << stock_quantity << '\n'
            << "Shelf Number: " << shelf_number << '\n'
            << "Box Number: " << box_number << '\n'
            << "Minimum Stock: " << min_stock << '\n';
    return details.str();
}
